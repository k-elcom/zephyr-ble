/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/logging/log.h>

#include "adv.h"
#include "blocking.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

/* The log shows which thread runs each callback. */

static void connected(struct bt_conn *conn, uint8_t err)
{
	if (!err) {
		LOG_INF("Connected, in %s", CURRENT_THREAD());
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	LOG_INF("Disconnected (reason 0x%02x), in %s", reason, CURRENT_THREAD());
}

BT_CONN_CB_DEFINE(link_cb) = {
	.connected = connected,
	.disconnected = disconnected,
};

int main(void)
{
	int err;

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth init failed (err %d)", err);
		return 0;
	}

	err = recv_phy_init();
	if (err) {
		LOG_ERR("L2CAP server registration failed (err %d)", err);
		return 0;
	}

	adv_start();
	return 0;
}
