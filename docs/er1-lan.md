# 太乙 ER1 恢复网口修复

适用设备为京东云太乙 ER1（JDCloud RE-CS-07，IPQ6018，机器编号 `0x08030203`）。感谢 [chenxin527 的 uBootKit 项目](https://github.com/chenxin527/uboot-qsdk12.5-build)。这次实测与 [上游 Issue 13](https://github.com/chenxin527/uboot-qsdk12.5-build/issues/13) 描述的现象相似。

## 复现和对照

测试电脑使用 Intel Ethernet Connection (7) I219-V，Windows 驱动 12.18.9.23，自动协商。单根网线直连，电脑固定 IPv4 地址为 `192.168.1.100/24`。HTTP 请求绑定有线网卡并绕过代理。

在原版 `3011049` 的默认选口设置下，LAN3 接线，按住 Reset 上电。蓝灯常亮后，网卡显示千兆连接，近一分钟内接收计数仍为 0，未能解析 `192.168.1.1` 的 MAC 地址。相同接线正常启动 r4002 可访问系统。只把原版的 `active_port` 设为 `3`，LAN3 恢复页即可打开。

## 原因分析和改动

上游 ER1 设备树定义四个 PHY，IPQ6018 驱动按五项分配并清零。未填入的第五项可能被当作 MDIO 地址 0。在这台机器的 r4002 下，地址 0 的寄存器 17 读数为 `0xffff`，也包含驱动用于判断连接的链路位。如果早期启动阶段返回同样的值，扫描可能在真实网口完成协商前就结束。缺少原版失败时的串口日志，尚未单独验证第五项是否为唯一原因。成功启动也曾打印 PHY ID 为 `0xffff`，单凭这条日志不能判断网络是否可用。

1. [设备树](../u-boot-2016/arch/arm/dts/ipq6018-jdcloud_re-cs-07.dts)显式标记未使用的第五项，并启用 ER1 专用的网口选择逻辑。
2. [EDMA 驱动](../u-boot-2016/drivers/net/ipq6018/ipq6018_edma.c)同时检查编译目标和当前设备树。只有 ER1 同时满足两个条件才启用这一路径。
3. [链路处理](../u-boot-2016/drivers/net/ipq6018/er1_lan.h)只检查 LAN1–LAN3，使用同一次寄存器读取的状态和速率，过滤超时、全 1、未完成协商及无效速率。至少一个 LAN 口可用后才报告成功。进入收包循环后约每 500 毫秒复查一次，仅在链路或速率变化时重配。
4. 引导阶段关闭 WAN 对应的 MAC。即使存在 `active_port=3` 也会尝试三个 LAN 口，不写入环境区。这个选择影响 U-Boot 的其他网络功能，但不修改 Linux 的网络配置。保留了原版通用 PHY 初始化和桥接方式。

## 一台设备的实测

本次只更新了活动引导副本，保留了原版备用副本，未验证自动回退。正常启动 r4002 通过。随后在每次只接一个 LAN 口的条件下，分别按住 Reset 上电，指示灯闪 3 次转常亮后松开。网卡完成协商后访问 [恢复页](http://192.168.1.1/)，检查主页、版本与系统信息。

| 接口 | MDIO 地址 | 速率 | 冷启动 HTTP 结果 |
|---|---|---|---|
| LAN1 | 25 | 1000 Mb/s | 200，版本与机型正确 |
| LAN2 | 26 | 1000 Mb/s | 200，版本与机型正确 |
| LAN3 | 27 | 1000 Mb/s | 200，版本与机型正确 |

首次尝试换口时未收到应答，无法确认当时接入的端口。后续在恢复页空闲时连续完成 LAN2 → LAN1、LAN1 → LAN3、LAN3 → LAN1，均由驱动日志确认新端口，网页可访问。未测多线并接、WAN 单独接入、DHCP、百兆实机、长期稳定性或其他机型。

**使用限制**　这是引导程序，错误写入或断电可能导致无法启动。原版网页升级可能同时改写两份引导。不要假定备用副本能自动接管。操作前应备份设备自己的引导与环境，并准备独立恢复途径。仅在隔离网络内直连，不要将恢复服务暴露到外网。写入期间不要拔线或断电。

## 版本与构建

发布文件为 `uboot-ipq60xx-jdcloud_re-cs-07-3011049-er1lan1.bin`，655360 字节，SHA-256 为

```text
345d7e73d5a11db70ccdb7a90a6d5a54fb9dbf75519a8b664679976a6447468f
```

实测镜像由[上游 3011049](https://github.com/chenxin527/uboot-qsdk12.5-build/commit/3011049917bfb2fdc9a141196b3a94b63e58b96a)加本分支三份源码改动构建。此 Fork 从上游归档时的 `9ce3157` 分出，[两个上游版本之间](https://github.com/chenxin527/uboot-qsdk12.5-build/compare/3011049917bfb2fdc9a141196b3a94b63e58b96a...9ce315735ac88fd0a7c7697bc527a8616ed0a972)只有 README 和工作流不同。版本后缀用于识别本次测试，不代表上游发布。

在 Ubuntu 24.04 x86_64 使用仓库自带的 GCC 5.2.0 和 Binutils 2.24.0，网页压缩工具为 html-minifier-terser 7.2.0、clean-css-cli 5.6.3、terser 5.44.1。先安装上游构建依赖。从本分支的干净检出目录根部执行以下命令。编译时间、工具版本等会影响文件摘要。

```bash
set -eu
cc -std=gnu11 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover \
    -Iu-boot-2016/drivers/net/ipq6018 -Iu-boot-2016/drivers/net/ipq_common \
    tests/er1/test-er1.c -o test-er1
./test-er1
export STAGING_DIR="$PWD/staging_dir" ARCH=arm CROSS_COMPILE=arm-openwrt-linux-
export TARGETCC=arm-openwrt-linux-gcc HOSTLDFLAGS="-L$STAGING_DIR/usr/lib -znow -zrelro -pie"
export PATH="$STAGING_DIR/toolchain-arm_cortex-a7_gcc-5.2.0_musl-1.1.16_eabi/bin:$PATH"
cd u-boot-2016
make ipq6018_jdcloud_re_cs_07_defconfig
: > .scmversion
make GIT_HASH=3011049-er1lan1 GIT_DIRTY=0
arm-openwrt-linux-strip u-boot -o u-boot.strip
python3 -B tools/elftombn.py -f ./u-boot.strip -o ./u-boot.mbn -v 6 -p ipq60xx
test "$(stat -c%s u-boot.mbn)" -le 655360
cp u-boot.mbn er1lan1-test.bin
truncate -s 655360 er1lan1-test.bin
python3 ../tests/er1/verify-er1.py er1lan1-test.bin
```

[主机测试](../tests/er1/test-er1.c)模拟三口链路的八种组合、速率变化、超时和插拔，不涵盖硬件转发或 TCP。向[镜像验证脚本](../tests/er1/verify-er1.py)追加上游 3011049 的 ER1 发布文件路径，可比较解析后的设备树与网页资源。请使用启用断言的默认模式运行测试。
