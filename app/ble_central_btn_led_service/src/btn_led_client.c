/* SPDX-License-Identifier: Apache-2.0 */

/*
 * GATT client for the button/LED service, with explicit discovery:
 *
 *   1. primary service (by UUID) -> handle range of the service
 *   2. characteristics in range  -> value handles of buttons and LEDs
 *   3. CCC descriptor of buttons -> where to write to enable notifications
 *
 * then subscribe. btn_led_client_ad.c is the same client letting the stack
 * find the CCC (CONFIG_BT_GATT_AUTO_DISCOVER_CCC).
 */

#include <string.h>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

#include "btn_led_client.h"
#include "uuid.h"

LOG_MODULE_REGISTER(client, LOG_LEVEL_INF);

/* Discovery outlives the function starting it, so its UUIDs must be static. */
static const struct bt_uuid_128 svc_uuid = BT_UUID_INIT_128(BT_UUID_BTN_LED_SVC_VAL);
static const struct bt_uuid_16 ccc_uuid = BT_UUID_INIT_16(BT_UUID_GATT_CCC_VAL);

static struct bt_conn *default_conn;
static uint16_t svc_end;    /* last handle of the service */
static uint16_t led_handle; /* 0 until discovered */

static struct bt_gatt_discover_params disc_params;
static struct bt_gatt_subscribe_params sub_params;
static struct bt_gatt_write_params write_params;

static uint8_t led_req;  /* LED state asked for by the application */
static uint8_t led_sent; /* LED state of the last write */
static atomic_t write_busy;

static const struct btn_led_client_cb *app_cb;

/* Notifications */

static uint8_t notify_cb(struct bt_conn *conn, struct bt_gatt_subscribe_params *params,
			 const void *data, uint16_t length)
{
	if (!data) {
		LOG_INF("Unsubscribed");
		return BT_GATT_ITER_STOP;
	}

	if (length == sizeof(uint8_t)) {
		uint8_t buttons = *(const uint8_t *)data & BTN_LED_MASK;

		LOG_INF("Notification: buttons 0x%02x", buttons);
		if (app_cb && app_cb->button_changed) {
			app_cb->button_changed(buttons);
		}
	}
	return BT_GATT_ITER_CONTINUE;
}

/* Response to the CCC write. */
static void subscribed(struct bt_conn *conn, uint8_t err, struct bt_gatt_subscribe_params *params)
{
	if (err) {
		LOG_ERR("Subscribe failed (ATT err 0x%02x)", err);
	} else {
		LOG_INF("Subscribed (CCC handle 0x%04x)", params->ccc_handle);
	}
}

static void subscribe(struct bt_conn *conn)
{
	int err;

	sub_params.notify = notify_cb;
	sub_params.subscribe = subscribed;
	sub_params.value = BT_GATT_CCC_NOTIFY;

	err = bt_gatt_subscribe(conn, &sub_params);
	if (err) {
		LOG_ERR("Subscribe failed (err %d)", err);
	}
}

/* Discovery */

static uint8_t discover_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			   struct bt_gatt_discover_params *params);

static void discover(struct bt_conn *conn, uint8_t type, const struct bt_uuid *uuid,
		     uint16_t start, uint16_t end)
{
	int err;

	disc_params.func = discover_cb;
	disc_params.type = type;
	disc_params.uuid = uuid;
	disc_params.start_handle = start;
	disc_params.end_handle = end;

	err = bt_gatt_discover(conn, &disc_params);
	if (err) {
		LOG_ERR("Discovery failed (err %d)", err);
	}
}

/* Called for every attribute found, and with attr == NULL when done. */
static uint8_t discover_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			   struct bt_gatt_discover_params *params)
{
	const struct bt_gatt_chrc *chrc;

	switch (params->type) {
	case BT_GATT_DISCOVER_PRIMARY:
		/* Step 1: the service, i.e. its range of handles. */
		if (!attr) {
			LOG_ERR("Service not found");
			return BT_GATT_ITER_STOP;
		}
		svc_end = ((const struct bt_gatt_service_val *)attr->user_data)->end_handle;
		LOG_INF("Service: handles 0x%04x..0x%04x", attr->handle, svc_end);

		discover(conn, BT_GATT_DISCOVER_CHARACTERISTIC, NULL, attr->handle + 1, svc_end);
		return BT_GATT_ITER_STOP;

	case BT_GATT_DISCOVER_CHARACTERISTIC:
		/* Step 2: the value handles of the two characteristics. */
		if (attr) {
			chrc = attr->user_data;
			if (bt_uuid_cmp(chrc->uuid, BT_UUID_BTN_STATE) == 0) {
				sub_params.value_handle = chrc->value_handle;
				LOG_INF("Buttons: value handle 0x%04x", chrc->value_handle);
			} else if (bt_uuid_cmp(chrc->uuid, BT_UUID_LED_VAL) == 0) {
				led_handle = chrc->value_handle;
				LOG_INF("LEDs: value handle 0x%04x", chrc->value_handle);
			}
			return BT_GATT_ITER_CONTINUE;
		}
		/* attr == NULL: no more characteristics in the service. */
		if (!sub_params.value_handle || !led_handle) {
			LOG_ERR("Characteristics not found");
			return BT_GATT_ITER_STOP;
		}

		discover(conn, BT_GATT_DISCOVER_DESCRIPTOR, &ccc_uuid.uuid,
			 sub_params.value_handle + 1, svc_end);
		return BT_GATT_ITER_STOP;

	case BT_GATT_DISCOVER_DESCRIPTOR:
		/* Step 3: the CCC of the buttons, then subscribe. */
		if (!attr) {
			LOG_ERR("CCC not found");
			return BT_GATT_ITER_STOP;
		}
		sub_params.ccc_handle = attr->handle;
		LOG_INF("Buttons: CCC handle 0x%04x", attr->handle);

		subscribe(conn);
		return BT_GATT_ITER_STOP;

	default:
		return BT_GATT_ITER_STOP;
	}
}

/* LED writes */

static void write_led(void);

static void write_rsp(struct bt_conn *conn, uint8_t err, struct bt_gatt_write_params *params)
{
	if (err) {
		LOG_ERR("LED write 0x%02x failed (ATT err 0x%02x)", led_sent, err);
	} else {
		LOG_INF("LED write 0x%02x done", led_sent);
	}

	atomic_clear(&write_busy);
	if (led_req != led_sent) {
		write_led(); /* The LEDs changed while the write was in flight. */
	}
}

/* One write request at a time: write_rsp() sends what changed meanwhile. */
static void write_led(void)
{
	int err;

	if (!led_handle || atomic_set(&write_busy, 1)) {
		return;
	}

	led_sent = led_req;
	write_params.func = write_rsp;
	write_params.handle = led_handle;
	write_params.offset = 0;
	write_params.data = &led_sent;
	write_params.length = sizeof(led_sent);

	err = bt_gatt_write(default_conn, &write_params);
	if (err) {
		LOG_ERR("LED write failed (err %d)", err);
		atomic_clear(&write_busy);
	}
}

/* Connection */

static void connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		return;
	}

	default_conn = bt_conn_ref(conn);
	memset(&sub_params, 0, sizeof(sub_params));

	/* Step 1 searches the whole attribute table of the server. */
	discover(conn, BT_GATT_DISCOVER_PRIMARY, &svc_uuid.uuid,
		 BT_ATT_FIRST_ATTRIBUTE_HANDLE, BT_ATT_LAST_ATTRIBUTE_HANDLE);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	if (conn != default_conn) {
		return;
	}

	led_handle = 0;
	bt_conn_unref(default_conn);
	default_conn = NULL;
}

BT_CONN_CB_DEFINE(client_conn_cb) = {
	.connected = connected,
	.disconnected = disconnected,
};

void btn_led_client_init(const struct btn_led_client_cb *cb)
{
	app_cb = cb;
}

void btn_led_client_led_write(uint8_t leds)
{
	leds &= BTN_LED_MASK;
	if (leds == led_req) {
		return;
	}
	led_req = leds;

	write_led();
}
