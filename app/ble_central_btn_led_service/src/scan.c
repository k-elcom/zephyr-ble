/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/logging/log.h>

#include "scan.h"
#include "uuid.h"

LOG_MODULE_REGISTER(scan, LOG_LEVEL_INF);

/* bt_data_parse() callback: look for our service in the 128-bit UUID lists. */
static bool find_service_uuid(struct bt_data *data, void *user_data)
{
	bool *found = user_data;
	struct bt_uuid_128 uuid;

	if (data->type != BT_DATA_UUID128_ALL && data->type != BT_DATA_UUID128_SOME) {
		return true; /* next AD field */
	}

	for (int i = 0; i + BT_UUID_SIZE_128 <= data->data_len; i += BT_UUID_SIZE_128) {
		bt_uuid_create(&uuid.uuid, &data->data[i], BT_UUID_SIZE_128);
		if (bt_uuid_cmp(&uuid.uuid, BT_UUID_BTN_LED_SVC) == 0) {
			*found = true;
			return false; /* stop parsing */
		}
	}
	return true;
}

static void device_found(const bt_addr_le_t *addr, int8_t rssi, uint8_t type,
			 struct net_buf_simple *ad)
{
	char addr_str[BT_ADDR_LE_STR_LEN];
	struct bt_conn *conn;
	bool found = false;
	int err;

	/* Connectable undirected advertising: carries AD and accepts a connection. */
	if (type != BT_GAP_ADV_TYPE_ADV_IND) {
		return;
	}

	bt_data_parse(ad, find_service_uuid, &found);
	if (!found) {
		return;
	}

	bt_addr_le_to_str(addr, addr_str, sizeof(addr_str));
	LOG_INF("Found %s (RSSI %d), connecting", addr_str, rssi);

	/* We have our server, no need to keep scanning. */
	err = bt_le_scan_stop();
	if (err) {
		LOG_ERR("Stop scanning failed (err %d)", err);
		return;
	}

	err = bt_conn_le_create(addr, BT_CONN_LE_CREATE_CONN, BT_LE_CONN_PARAM_DEFAULT, &conn);
	if (err) {
		LOG_ERR("Create connection failed (err %d)", err);
		scan_start();
		return;
	}

	/* The stack keeps its own reference until the connection is gone. */
	bt_conn_unref(conn);
}

int scan_start(void)
{
	/*
	 * Passive scanning is enough: the server puts the service UUID in the
	 * advertising data, only its name goes to the scan response.
	 */
	int err = bt_le_scan_start(BT_LE_SCAN_PASSIVE, device_found);

	if (err) {
		LOG_ERR("Scanning failed to start (err %d)", err);
	} else {
		LOG_INF("Scanning for the button/LED service");
	}
	return err;
}

static void connected(struct bt_conn *conn, uint8_t err)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
	if (err) {
		LOG_WRN("Connecting to %s failed (err 0x%02x)", addr, err);
	} else {
		LOG_INF("Connected to %s", addr);
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	LOG_INF("Disconnected (reason 0x%02x)", reason);
}

/*
 * The connection object is free again, after a disconnect or a failed
 * connection attempt: scan so we can connect anew.
 */
static void recycled(void)
{
	scan_start();
}

BT_CONN_CB_DEFINE(scan_conn_cb) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = recycled,
};
