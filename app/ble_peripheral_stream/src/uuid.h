/* SPDX-License-Identifier: Apache-2.0 */

#ifndef UUID_H_
#define UUID_H_

#include <zephyr/bluetooth/uuid.h>

/*
 * Stream service (primary, stream.c): 69ff0270-10f5-4673-a3ff-84d67eaf1aab
 *   Control   ...271  write: what to transfer, and how
 *   CRC       ...272  read:  CRC32 of the last upload
 *
 * GATT transfer service (secondary, gatt_transfer.c): ...273
 *   Data      ...274  write, write without response, notify
 *   Data ack  ...275  indicate
 */
#define BT_UUID_STREAM_SVC_VAL \
	BT_UUID_128_ENCODE(0x69ff0270, 0x10f5, 0x4673, 0xa3ff, 0x84d67eaf1aab)
#define BT_UUID_STREAM_CONTROL_VAL \
	BT_UUID_128_ENCODE(0x69ff0271, 0x10f5, 0x4673, 0xa3ff, 0x84d67eaf1aab)
#define BT_UUID_STREAM_CRC_VAL \
	BT_UUID_128_ENCODE(0x69ff0272, 0x10f5, 0x4673, 0xa3ff, 0x84d67eaf1aab)
#define BT_UUID_GATT_TRANSFER_SVC_VAL \
	BT_UUID_128_ENCODE(0x69ff0273, 0x10f5, 0x4673, 0xa3ff, 0x84d67eaf1aab)
#define BT_UUID_GATT_TRANSFER_DATA_VAL \
	BT_UUID_128_ENCODE(0x69ff0274, 0x10f5, 0x4673, 0xa3ff, 0x84d67eaf1aab)
#define BT_UUID_GATT_TRANSFER_DATA_ACK_VAL \
	BT_UUID_128_ENCODE(0x69ff0275, 0x10f5, 0x4673, 0xa3ff, 0x84d67eaf1aab)

#define BT_UUID_STREAM_SVC             BT_UUID_DECLARE_128(BT_UUID_STREAM_SVC_VAL)
#define BT_UUID_STREAM_CONTROL         BT_UUID_DECLARE_128(BT_UUID_STREAM_CONTROL_VAL)
#define BT_UUID_STREAM_CRC             BT_UUID_DECLARE_128(BT_UUID_STREAM_CRC_VAL)
#define BT_UUID_GATT_TRANSFER_SVC      BT_UUID_DECLARE_128(BT_UUID_GATT_TRANSFER_SVC_VAL)
#define BT_UUID_GATT_TRANSFER_DATA     BT_UUID_DECLARE_128(BT_UUID_GATT_TRANSFER_DATA_VAL)
#define BT_UUID_GATT_TRANSFER_DATA_ACK BT_UUID_DECLARE_128(BT_UUID_GATT_TRANSFER_DATA_ACK_VAL)

#endif /* UUID_H_ */
