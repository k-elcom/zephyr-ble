/* SPDX-License-Identifier: Apache-2.0 */

#include <string.h>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/crc.h>

#include "stream.h"
#include "transfer.h"
#include "uuid.h"

LOG_MODULE_REGISTER(stream, LOG_LEVEL_INF);

/*
 * The Stream service: the host says what it is going to transfer and how,
 * then moves the data over GATT or an L2CAP channel (the transports, one
 * file each). This file keeps the data and checks the transfer.
 *
 * Control (write): u8 op, u8 via, u32 size (little-endian)
 *   op    1 upload (host -> device), 2 download (device -> host)
 *   via   enum stream_via
 *   size  upload: up to STREAM_BUF_SIZE; download: up to the last upload
 * The write response is the go-ahead; an ATT error refuses the transfer.
 *
 * CRC (read): u32 CRC32 of the last complete upload, 0 until it is complete.
 */
enum { OP_UPLOAD = 1, OP_DOWNLOAD };

struct control {
	uint8_t op;
	uint8_t via;
	uint32_t size;
} __packed;

static const char *const via_name[] = {
	[STREAM_VIA_GATT] = "GATT",
	[STREAM_VIA_GATT_ACK] = "GATT acknowledged",
	[STREAM_VIA_L2CAP] = "L2CAP recv",
	[STREAM_VIA_L2CAP_SEG] = "L2CAP seg_recv",
};

/* The data: uploaded by the host, sent back on download. */
static uint8_t data_buf[STREAM_BUF_SIZE];
static uint32_t data_len; /* of the last complete upload */
static uint32_t data_crc; /* of the last complete upload: the CRC characteristic */

/* The transfer the host announced. */
struct transfer {
	uint8_t op; /* 0 once it is over */
	enum stream_via via;
	uint32_t size;
	uint32_t done;
	uint32_t crc;
	int64_t start;
};

static struct transfer xfer;

/* A download is being sent. */
static atomic_t sending;

static ssize_t write_control(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			     const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	const struct control *ctl = buf;
	uint32_t size;

	if (offset != 0 || len != sizeof(*ctl)) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	if (atomic_get(&sending)) {
		return BT_GATT_ERR(BT_ATT_ERR_PROCEDURE_IN_PROGRESS);
	}

	/* A download sends back (part of) the last upload. */
	size = sys_le32_to_cpu(ctl->size);
	if ((ctl->op != OP_UPLOAD && ctl->op != OP_DOWNLOAD) ||
	    ctl->via < STREAM_VIA_GATT || ctl->via > STREAM_VIA_L2CAP_SEG ||
	    size == 0 || size > (ctl->op == OP_UPLOAD ? sizeof(data_buf) : data_len)) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}

	xfer = (struct transfer){ .op = ctl->op, .via = ctl->via, .size = size };
	if (ctl->op == OP_UPLOAD) {
		/* The old data gets overwritten. */
		data_len = 0;
		data_crc = 0;
	}
	LOG_INF("%s of %u B over %s", ctl->op == OP_UPLOAD ? "Upload" : "Download", size,
		via_name[ctl->via]);

	/* GATT has no channel to open: start now. L2CAP starts when the host opens it. */
	if (ctl->via == STREAM_VIA_GATT || ctl->via == STREAM_VIA_GATT_ACK) {
		if (ctl->op == OP_UPLOAD) {
			gatt_recv_start();
		} else {
			gatt_send_start(conn, ctl->via);
		}
	}
	return len;
}

static ssize_t read_crc(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
			uint16_t len, uint16_t offset)
{
	uint32_t crc = sys_cpu_to_le32(data_crc);

	return bt_gatt_attr_read(conn, attr, buf, len, offset, &crc, sizeof(crc));
}

BT_GATT_SERVICE_DEFINE(stream_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_STREAM_SVC),

	/* The GATT transfer is a service of its own (gatt_transfer.c). */
	BT_GATT_INCLUDE_SERVICE((void *)attr_gatt_transfer_svc),

	BT_GATT_CHARACTERISTIC(BT_UUID_STREAM_CONTROL, BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_WRITE, NULL, write_control, NULL),

	BT_GATT_CHARACTERISTIC(BT_UUID_STREAM_CRC, BT_GATT_CHRC_READ,
			       BT_GATT_PERM_READ, read_crc, NULL, NULL),
);

static void log_done(const char *what)
{
	uint32_t ms = MAX(k_uptime_get() - xfer.start, 1);

	LOG_INF("%s over %s: %u B in %u ms, %u KB/s", what, via_name[xfer.via], xfer.size, ms,
		(uint32_t)((uint64_t)xfer.size * 1000 / 1024 / ms));
}

int stream_received(enum stream_via via, const uint8_t *data, uint16_t len)
{
	if (xfer.op != OP_UPLOAD || xfer.via != via) {
		LOG_WRN("Data over %s, but no upload over it announced", via_name[via]);
		return -EINVAL;
	}
	if (len > xfer.size - xfer.done) {
		LOG_ERR("Upload over %s: more data than announced", via_name[via]);
		xfer.op = 0;
		return -EMSGSIZE;
	}

	if (xfer.done == 0) {
		xfer.start = k_uptime_get();
	}
	memcpy(&data_buf[xfer.done], data, len);
	xfer.crc = crc32_ieee_update(xfer.crc, data, len);
	xfer.done += len;

	if (xfer.done < xfer.size) {
		return xfer.size - xfer.done;
	}

	data_len = xfer.size;
	data_crc = xfer.crc;
	xfer.op = 0;
	log_done("Upload");
	LOG_INF("CRC32 0x%08x", data_crc);
	return 0;
}

uint32_t stream_read_start(enum stream_via via, const uint8_t **data)
{
	if (xfer.op != OP_DOWNLOAD || xfer.via != via || !atomic_cas(&sending, 0, 1)) {
		return 0;
	}

	xfer.op = 0; /* sent once */
	xfer.start = k_uptime_get();
	*data = data_buf;
	return xfer.size;
}

void stream_read_done(int err)
{
	if (err) {
		LOG_WRN("Download over %s aborted (err %d)", via_name[xfer.via], err);
	} else {
		log_done("Download");
	}
	atomic_set(&sending, 0);
}
