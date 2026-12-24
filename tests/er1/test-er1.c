/* SPDX-License-Identifier: GPL-2.0-only
 * Run from the patched repository root:
 * cc -std=gnu11 -O2 -Wall -Wextra -Werror -Iu-boot-2016/drivers/net/ipq6018 \
 *    -Iu-boot-2016/drivers/net/ipq_common tests/er1/test-er1.c -o test-er1 && ./test-er1
 */
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef unsigned long ulong;
#define MALIBU_PHY_TYPE 1
#define IPQ6018_PHY_MAX 5
struct phy_record { int phy_address, phy_type; };
static struct phy_record records[5], *phy_info[5];
static int status[32], reads, macs, bridge, resets, clocks[5];
static ulong ticks;
static ulong get_timer(ulong last) { return ticks - last; }
static int ipq_mdio_read(int address, int reg, void *data) {
	assert(address >= 25 && address <= 27 && reg == 17 && !data);
	reads++;
	return status[address];
}
static void ppe_port_bridge_txmac_set(int p, int on_off) {
	assert(p >= 1 && p <= 5 && on_off == 1);
	bridge &= ~(1 << (p - 1));
}
static void ipq6018_gmac_port_disable(int p) {
	assert(p >= 0 && p < 5);
	macs &= ~(1 << p);
}
static void ipq6018_speed_clock_set(int p, int a, int b) {
	assert(p > 0 && p < 4 && !(macs & (1 << p)));
	assert((a == 0x101 && b == 0) || (a == 0x109 && (b == 9 || b == 0)));
	clocks[p] = a == 0x101 ? 2 : b == 9 ? 0 : 1;
}
static void ipq6018_port_mac_clock_reset(int p) {
	assert(p > 0 && p < 4);
	resets++;
}
static void ipq6018_pqsgmii_speed_set(int p, int speed, int down) {
	assert(p > 0 && p < 4 && speed == clocks[p] && !down);
	macs |= 1 << p;
	bridge |= 1 << p;
}
#include "er1_lan.h"
static void next_poll(void) { ticks += 500; er1_poll(); }
static void check_mask(int mask) { assert(macs == mask && bridge == mask); }

int main(void) {
	int p, mask, q;
	for (p = 0; p < 5; p++) {
		phy_info[p] = &records[p];
		records[p].phy_address = 24 + p;
		records[p].phy_type = p == 4 ? 255 : 1;
	}
	status[0] = 0xffff;
	status[24] = status[28] = 0xbc5c;
	next_poll(); assert(reads == 0);
	er1_enabled = 1;
	for (mask = 0; mask < 8; mask++) {
		for (p = 1; p <= 3; p++)
			status[24+p] = (mask & (1 << (p-1))) ? 0xbc5c : 0x0010;
		macs = bridge = 31;
		assert(er1_start() == (mask ? 0 : -1));
		check_mask(mask << 1);
	}
	puts("PASS all eight LAN link combinations, including WAN-only and simultaneous links");
	status[25]=0xffff; status[26]=-110; status[27]=0xcc00;
	next_poll(); check_mask(0);
	status[25]=0x8400; status[26]=0x8800; status[27]=0;
	assert(er1_start() == -1); check_mask(0);
	status[25]=0xbc5c; ticks+=499; er1_poll(); check_mask(0);
	ticks++; er1_poll(); check_mask(2);
	q=resets; next_poll(); next_poll(); assert(resets==q);
	puts("PASS invalid reads, timeout, unnegotiated link, delayed plug and steady link");
	for (p = 1; p <= 3; p++) {
		memset(status,0,sizeof(status));
		status[24+p]=0xbc5c; next_poll(); check_mask(1 << p); assert(clocks[p]==2);
		status[24+p]=0x6c00; next_poll(); check_mask(1 << p); assert(clocks[p]==1);
		status[24+p]=0x2c00; next_poll(); check_mask(1 << p); assert(clocks[p]==0);
		status[24+p]=0; next_poll(); check_mask(0);
		status[24+p]=0x2c00; next_poll(); check_mask(1 << p);
	}
	status[27] = 0xbc5c; records[3].phy_address=24;
	next_poll(); check_mask(0);
	puts("PASS unplug, replug, port changes, 10/100/1000, address mismatch");
	return 0;
}
