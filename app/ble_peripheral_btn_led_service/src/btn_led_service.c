/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/gatt.h>
#include <zephyr/sys/util.h>

#include "btn_led_service.h"
#include "uuid.h"

/* Cached state - reads never touch the hardware. */
static uint8_t btn_state;
static uint8_t led_state;

static const struct btn_led_service_cb *app_cb;

static ssize_t read_btn(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			void *buf, uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, &btn_state, sizeof(btn_state));
}

static ssize_t read_led(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			void *buf, uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, &led_state, sizeof(led_state));
}

static ssize_t write_led(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			 const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	if (offset != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	if (len != sizeof(led_state)) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}

	led_state = *(const uint8_t *)buf & BTN_LED_MASK;

	if (app_cb && app_cb->led_changed) {
		app_cb->led_changed(led_state);
	}
	return len;
}

BT_GATT_SERVICE_DEFINE(btn_led_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_BTN_LED_SVC),

	/* Buttons: read + notify */
	BT_GATT_CHARACTERISTIC(BT_UUID_BTN_STATE,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_READ, read_btn, NULL, NULL),
	BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

	/* LEDs: read + write */
	BT_GATT_CHARACTERISTIC(BT_UUID_LED_VAL,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
			       read_led, write_led, NULL),
);

void btn_led_service_init(const struct btn_led_service_cb *cb)
{
	app_cb = cb;
}

void btn_led_service_button_update(uint8_t buttons)
{
	buttons &= BTN_LED_MASK;
	if (buttons == btn_state) {
		return;
	}
	btn_state = buttons;

	/* Error (e.g. nobody subscribed) is expected and harmless. */
	(void)bt_gatt_notify_uuid(NULL, BT_UUID_BTN_STATE, btn_led_svc.attrs,
				  &btn_state, sizeof(btn_state));
}
