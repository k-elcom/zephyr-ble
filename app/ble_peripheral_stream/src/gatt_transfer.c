/* SPDX-License-Identifier: Apache-2.0 */

#include <string.h>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>

#include "stream.h"
#include "transfer.h"
#include "uuid.h"

LOG_MODULE_REGISTER(gatt_transfer, LOG_LEVEL_INF);

/*
 * Data transfer over GATT.
 *
 * GATT moves single values of at most ATT MTU - 3 bytes, so the data goes in
 * chunks: a u16 sequence number (from 0, little-endian), then the bytes.
 * Write commands and notifications are not acknowledged, and a stack may
 * drop them when its queues are full: a gap in the sequence numbers shows it.
 *
 * Acknowledged (STREAM_VIA_GATT_ACK), the host sends write requests, each
 * answered by the stack, and the device sends indications, each confirmed
 * by the host: one chunk per round trip.
 */
#define SEQ_LEN 2

static ssize_t write_data(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			  const void *buf, uint16_t len, uint16_t offset, uint8_t flags);

BT_GATT_SERVICE_DEFINE(gatt_transfer_svc,
	/* Secondary: used through the Stream service, which includes it. */
	BT_GATT_SECONDARY_SERVICE(BT_UUID_GATT_TRANSFER_SVC),

	/* Upload: write without response, or write (acknowledged). Download: notify. */
	BT_GATT_CHARACTERISTIC(BT_UUID_GATT_TRANSFER_DATA,
			       BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP |
			       BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_WRITE, NULL, write_data, NULL),
	BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

	/*
	 * Download, acknowledged: indicate. A characteristic of its own: where
	 * both are offered, BlueZ subscribes to notifications.
	 */
	BT_GATT_CHARACTERISTIC(BT_UUID_GATT_TRANSFER_DATA_ACK, BT_GATT_CHRC_INDICATE,
			       BT_GATT_PERM_NONE, NULL, NULL, NULL),
	BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
);

/* Upload, in the Bluetooth RX thread. */

static uint16_t next_seq;
static bool lost; /* a chunk went missing: ignore the rest of the upload */

void gatt_recv_start(void)
{
	next_seq = 0;
	lost = false;
}

static ssize_t write_data(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			  const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	/* A write command is plain GATT, a write request acknowledged. */
	enum stream_via via = (flags & BT_GATT_WRITE_FLAG_CMD) ? STREAM_VIA_GATT
							       : STREAM_VIA_GATT_ACK;
	const uint8_t *chunk = buf;
	uint16_t seq;

	if (offset != 0 || len < SEQ_LEN) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	if (lost) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}

	seq = sys_get_le16(chunk);
	if (seq != next_seq) {
		LOG_ERR("Chunk %u lost (got %u)", next_seq, seq);
		lost = true;
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	if (stream_received(via, &chunk[SEQ_LEN], len - SEQ_LEN) < 0) {
		lost = true;
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}

	next_seq++;
	return len;
}

/* Download, in a thread of its own. */

static struct bt_conn *send_conn;
static enum stream_via send_via;
static K_SEM_DEFINE(send_sem, 0, 1);

void gatt_send_start(struct bt_conn *conn, enum stream_via via)
{
	send_conn = bt_conn_ref(conn);
	send_via = via;
	k_sem_give(&send_sem);
}

static struct bt_gatt_indicate_params ind_params;
static K_SEM_DEFINE(ind_sem, 0, 1);
static uint8_t ind_err;

static void indicated(struct bt_conn *conn, struct bt_gatt_indicate_params *params, uint8_t err)
{
	ind_err = err;
	k_sem_give(&ind_sem);
}

/* One chunk: a notification, or an indication that waits for the host's confirmation. */
static int send_chunk(const uint8_t *chunk, uint16_t len)
{
	int err;

	if (send_via == STREAM_VIA_GATT) {
		return bt_gatt_notify(send_conn, &gatt_transfer_svc.attrs[2], chunk, len);
	}

	ind_params = (struct bt_gatt_indicate_params){
		.attr = &gatt_transfer_svc.attrs[5],
		.func = indicated,
		.data = chunk,
		.len = len,
	};
	err = bt_gatt_indicate(send_conn, &ind_params);
	if (!err) {
		k_sem_take(&ind_sem, K_FOREVER);
		err = ind_err ? -EIO : 0;
	}
	return err;
}

/*
 * bt_gatt_notify() blocks while all ATT buffers are in use, which paces the
 * loop to the link, and an indication waits for its confirmation. Waiting
 * like that is not allowed in the Bluetooth RX thread.
 */
static void sender(void *p1, void *p2, void *p3)
{
	/* The largest value: ATT MTU - 3 (opcode + handle). */
	static uint8_t chunk[CONFIG_BT_L2CAP_TX_MTU - 3];

	for (;;) {
		const uint8_t *data;
		uint32_t size;
		uint16_t mtu;
		uint16_t max;
		uint16_t seq = 0;
		int err;

		k_sem_take(&send_sem, K_FOREVER);
		size = stream_read_start(send_via, &data);
		mtu = bt_gatt_get_mtu(send_conn);
		err = (mtu > 3 + SEQ_LEN) ? 0 : -ENOTCONN;
		max = MIN(mtu - 3, sizeof(chunk)) - SEQ_LEN;

		for (uint32_t off = 0; off < size && !err; off += max) {
			uint16_t n = MIN(max, size - off);

			sys_put_le16(seq++, chunk);
			memcpy(&chunk[SEQ_LEN], &data[off], n);
			err = send_chunk(chunk, SEQ_LEN + n);
		}

		if (size) {
			stream_read_done(err);
		}
		bt_conn_unref(send_conn);
	}
}

K_THREAD_DEFINE(gatt_sender, 1536, sender, NULL, NULL, NULL, 7, 0, 0);
