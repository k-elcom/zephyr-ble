/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/logging/log.h>

#include "adv.h"
#include "uuid.h"

LOG_MODULE_REGISTER(adv, LOG_LEVEL_INF);

/*
 * Why the data is split between AD and SD:
 *
 * Legacy advertising carries at most 31 bytes of payload in the advertising
 * data (AD) packet, and another 31 bytes in the scan response (SD) packet.
 * Every field costs its data plus 2 bytes (length + type).
 *
 *   AD: flags (3) + UUID128 (2 + 16 = 18) = 21 bytes, 10 bytes left, which is
 *       room for a name of 8 characters at most.
 *   SD: the complete name, with the full 31 bytes available.
 *
 * So the service UUID is advertised in AD and the name (CONFIG_BT_DEVICE_NAME)
 * in SD; active scanners request the scan response automatically.
 */
static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_BTN_LED_SVC_VAL),
};

static const struct bt_data sd[] = {
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME,
		sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

int adv_start(void)
{
	int err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad),
				  sd, ARRAY_SIZE(sd));

	if (err) {
		LOG_ERR("Advertising failed to start (err %d)", err);
	} else {
		LOG_INF("Advertising as \"%s\"", CONFIG_BT_DEVICE_NAME);
	}
	return err;
}

/* The connection object is free again: advertise so we can be connected anew. */
static void recycled(void)
{
	adv_start();
}

BT_CONN_CB_DEFINE(conn_cb) = {
	.recycled = recycled,
};
