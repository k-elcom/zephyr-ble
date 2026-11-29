/* SPDX-License-Identifier: Apache-2.0 */

#ifndef UUID_H_
#define UUID_H_

#include <zephyr/bluetooth/uuid.h>

/*
 * UUID for Button LED service: dfaff500-6ad7-4572-875a-3e03eb077d9d
 */
#define BT_UUID_BTN_LED_SVC_VAL BT_UUID_128_ENCODE(0xdfaff500, 0x6ad7, 0x4572, 0x875a, 0x3e03eb077d9d)
#define BT_UUID_BTN_STATE_VAL   BT_UUID_128_ENCODE(0xdfaff501, 0x6ad7, 0x4572, 0x875a, 0x3e03eb077d9d)
#define BT_UUID_LED_VAL_VAL     BT_UUID_128_ENCODE(0xdfaff502, 0x6ad7, 0x4572, 0x875a, 0x3e03eb077d9d)

#define BT_UUID_BTN_LED_SVC BT_UUID_DECLARE_128(BT_UUID_BTN_LED_SVC_VAL)
#define BT_UUID_BTN_STATE   BT_UUID_DECLARE_128(BT_UUID_BTN_STATE_VAL)
#define BT_UUID_LED_VAL     BT_UUID_DECLARE_128(BT_UUID_LED_VAL_VAL)

#endif /* UUID_H_ */
