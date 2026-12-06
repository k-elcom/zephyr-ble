/* SPDX-License-Identifier: Apache-2.0 */

#ifndef TRANSFER_H_
#define TRANSFER_H_

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/l2cap.h>

#include "stream.h"

/*
 * The transports, one file each. They only move the bytes: what to move,
 * and the checks, are in stream.c.
 */

/*
 * gatt_transfer.c: a GATT service of its own, included by the Stream
 * service. BT_GATT_SERVICE_DEFINE(gatt_transfer_svc, ...) names its
 * attribute array attr_gatt_transfer_svc.
 */
extern const struct bt_gatt_attr attr_gatt_transfer_svc[];

/** Upload over GATT announced: chunks count from 0 again. */
void gatt_recv_start(void);

/** Download over GATT (@p via) announced: send it. */
void gatt_send_start(struct bt_conn *conn, enum stream_via via);

/* l2cap_recv.c, l2cap_seg_recv.c: one L2CAP server each. */
int l2cap_recv_init(void);
int l2cap_seg_recv_init(void);

/** l2cap_send.c: send the download announced for @p via, if any, over @p chan. */
void l2cap_send_start(struct bt_l2cap_le_chan *chan, enum stream_via via);

#endif /* TRANSFER_H_ */
