/* SPDX-License-Identifier: GPL-2.0-only */
/* JDCloud ER1 (RE-CS-07): PSGMII ports 1..3 only. Included by ipq6018_edma.c. */
#ifndef ER1_LAN_H
#define ER1_LAN_H

#include "ipq_qca8075.h"

#define ER1_POLL_MS 500
static int er1_enabled;
static ulong er1_last_poll;
static int er1_speed[4];

/* Read speed and link in the same sample. All-ones also has LINK_PASS set. */
static int er1_link_speed(int port)
{
	int reg;

	if (!phy_info[port] || phy_info[port]->phy_type != MALIBU_PHY_TYPE ||
	    phy_info[port]->phy_address != 24 + port)
		return 0;

	reg = ipq_mdio_read(phy_info[port]->phy_address,
			    QCA8075_PHY_SPEC_STATUS, NULL);
	if (reg < 0 || reg >= 0xffff || !(reg & QCA8075_STATUS_LINK_PASS) ||
	    !(reg & QCA8075_STATUS_RESOVLED))
		return 0;

	switch (reg & QCA8075_STATUS_SPEED_MASK) {
	case QCA8075_STATUS_SPEED_1000MBS: return 1000;
	case QCA8075_STATUS_SPEED_100MBS:  return 100;
	case QCA8075_STATUS_SPEED_10MBS:   return 10;
	default: return 0;
	}
}

static void er1_disable(int port)
{
	ppe_port_bridge_txmac_set(port + 1, 1);
	ipq6018_gmac_port_disable(port);
}

static int er1_update_links(void)
{
	int i, speed, links = 0;

	for (i = 1; i <= 3; i++) {
		speed = er1_link_speed(i);
		if (speed)
			links++;
		if (speed == er1_speed[i])
			continue;

		if (er1_speed[i])
			er1_disable(i);
		er1_speed[i] = speed;
		if (!speed) {
			printf("ER1 LAN%d down\n", i);
			continue;
		}

		/* Same dividers and MAC encodings as the IPQ6018 PSGMII path. */
		ipq6018_speed_clock_set(i, speed == 1000 ? 0x101 : 0x109,
					speed == 10 ? 0x9 : 0);
		ipq6018_port_mac_clock_reset(i);
		ipq6018_pqsgmii_speed_set(i, speed == 1000 ? 2 :
					  speed == 100 ? 1 : 0, 0);
		printf("ER1 LAN%d (MDIO %d) up %d Mb/s\n", i, 24 + i, speed);
	}
	er1_last_poll = get_timer(0);
	return links ? 0 : -1;
}

static int er1_start(void)
{
	int i;

	/* Keep the stock active_port fallback intact in flash. */
	for (i = 0; i < IPQ6018_PHY_MAX; i++)
		er1_disable(i);
	memset(er1_speed, 0, sizeof(er1_speed));
	return er1_update_links();
}

static void er1_poll(void)
{
	if (er1_enabled && get_timer(er1_last_poll) >= ER1_POLL_MS)
		er1_update_links();
}
#endif
