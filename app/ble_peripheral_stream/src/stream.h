/* SPDX-License-Identifier: Apache-2.0 */

#ifndef STREAM_H_
#define STREAM_H_

#include <stdint.h>

/*
 * The Stream service (stream.c): the host announces a transfer in the
 * Control characteristic, then moves the data in one of these ways. Each
 * way is implemented in its own file and only moves the bytes; stream.c
 * keeps the data and checks the transfer.
 */
enum stream_via {
	STREAM_VIA_GATT = 1,  /* gatt_transfer.c: write commands, notifications */
	STREAM_VIA_GATT_ACK,  /* gatt_transfer.c: write requests, indications */
	STREAM_VIA_L2CAP,     /* l2cap_recv.c: L2CAP channel, recv API */
	STREAM_VIA_L2CAP_SEG, /* l2cap_seg_recv.c: L2CAP channel, seg_recv API */
};

/** Largest upload: the data is kept in RAM, see README.md. */
#define STREAM_BUF_SIZE (128 * 1024)

/**
 * Upload: data received over @p via.
 *
 * @return bytes still expected (0: the upload is complete), or a negative
 *         error if no upload over @p via is going on or this is too much.
 */
int stream_received(enum stream_via via, const uint8_t *data, uint16_t len);

/**
 * Download: the data the host asked for over @p via.
 *
 * @return its size, 0 if the host asked for no download over @p via.
 */
uint32_t stream_read_start(enum stream_via via, const uint8_t **data);

/** Download sent (@p err 0) or aborted. */
void stream_read_done(int err);

#endif /* STREAM_H_ */
