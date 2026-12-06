/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/logging/log.h>

#include "adv.h"

LOG_MODULE_REGISTER(adv, LOG_LEVEL_INF);

/* The host script looks for the name: flags (3 bytes) + name (2 + 25 bytes). */
static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME,
		sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

#define ADV_SLOW BT_LE_ADV_PARAM(BT_LE_ADV_OPT_CONN, BT_GAP_ADV_SLOW_INT_MIN, \
				 BT_GAP_ADV_SLOW_INT_MAX, NULL)

int adv_start(bool fast)
{
	int err;

	(void)bt_le_adv_stop();
	err = bt_le_adv_start(fast ? BT_LE_ADV_CONN_FAST_1 : ADV_SLOW, ad, ARRAY_SIZE(ad),
			      NULL, 0);
	if (err) {
		LOG_ERR("Advertising failed to start (err %d)", err);
	} else {
		LOG_INF("Advertising %s as \"%s\"", fast ? "fast" : "slowly",
			CONFIG_BT_DEVICE_NAME);
	}
	return err;
}
