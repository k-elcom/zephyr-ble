/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/logging/log.h>

#include "adv.h"
#include "transfer.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

/* The link parameters decide the throughput: log them, ask for the largest packets. */

static void connected(struct bt_conn *conn, uint8_t err)
{
	struct bt_conn_info info;

	if (err) {
		return;
	}
	if (!bt_conn_get_info(conn, &info)) {
		LOG_INF("Connected, interval %u us", info.le.interval_us);
	}

	/*
	 * Ask for the 2M PHY, then for 251-byte radio packets (in phy_updated):
	 * not every central does it, and the controller may refuse to start
	 * both procedures at once. Seen: a Zephyr controller under BlueZ stays
	 * on 1M, and an Intel AX211 left our TX side at 27 bytes.
	 */
	if (bt_conn_le_phy_update(conn, BT_CONN_LE_PHY_PARAM_2M)) {
		(void)bt_conn_le_data_len_update(conn, BT_LE_DATA_LEN_PARAM_MAX);
	}
}

static void param_updated(struct bt_conn *conn, uint16_t interval, uint16_t latency,
			  uint16_t timeout)
{
	LOG_INF("Interval %u us, latency %u", interval * 1250U, latency);
}

static const char *phy_name(uint8_t phy)
{
	return phy == BT_GAP_LE_PHY_2M ? "2M" : phy == BT_GAP_LE_PHY_1M ? "1M" : "coded";
}

static void phy_updated(struct bt_conn *conn, struct bt_conn_le_phy_info *phy)
{
	LOG_INF("PHY TX %s, RX %s", phy_name(phy->tx_phy), phy_name(phy->rx_phy));
	(void)bt_conn_le_data_len_update(conn, BT_LE_DATA_LEN_PARAM_MAX);
}

static void data_len_updated(struct bt_conn *conn, struct bt_conn_le_data_len_info *len)
{
	LOG_INF("Data length TX %u, RX %u bytes", len->tx_max_len, len->rx_max_len);
}

BT_CONN_CB_DEFINE(link_cb) = {
	.connected = connected,
	.le_param_updated = param_updated,
	.le_phy_updated = phy_updated,
	.le_data_len_updated = data_len_updated,
};

int main(void)
{
	int err;

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth init failed (err %d)", err);
		return 0;
	}

	/* The GATT services are static; the L2CAP servers need registering. */
	err = l2cap_recv_init();
	if (!err) {
		err = l2cap_seg_recv_init();
	}
	if (err) {
		LOG_ERR("L2CAP server registration failed (err %d)", err);
		return 0;
	}

	adv_start();
	return 0;
}
