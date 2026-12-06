/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/l2cap.h>
#include <zephyr/logging/log.h>

#include "stream.h"
#include "transfer.h"

LOG_MODULE_REGISTER(l2cap_seg_recv, LOG_LEVEL_INF);

/*
 * Data transfer over an L2CAP connection-oriented channel, received with the
 * segment API (seg_recv, CONFIG_BT_L2CAP_SEG_RECV, experimental in Zephyr
 * 4.4): the stack hands over each segment as it arrives, and the application
 * gives the credits itself. So it can give them in advance: the peer never
 * waits for one, and the transfer runs at the speed of the link.
 *
 * The channel splits SDUs into segments and holds the sender back while the
 * receiver has no credits left, so the data is just streamed: no chunks, no
 * sequence numbers. The device closes the channel when all of it is in.
 */

/* Fixed PSM from the dynamic range (0x0080-0x00ff): the host knows where to connect. */
#define PSM 0x0081

/* Segments of one 251-byte radio packet. */
#define RX_MPS BT_L2CAP_RX_MTU

/* Largest SDU: 8 full segments (the first one carries the 2-byte SDU length). */
#define RX_MTU (8 * RX_MPS - BT_L2CAP_SDU_HDR_SIZE)

/* Segments the peer may send ahead. */
#define RX_CREDITS 16

static struct bt_l2cap_le_chan le_chan;

/*
 * One segment. Zephyr 4.4 calls it from the system workqueue, 4.5 from the
 * Bluetooth RX thread: no blocking in either.
 */
static void seg_recv(struct bt_l2cap_chan *chan, size_t sdu_len, off_t seg_offset,
		     struct net_buf_simple *seg)
{
	if (stream_received(STREAM_VIA_L2CAP_SEG, seg->data, seg->len) <= 0) {
		/* All data is in, or an error: closing tells the host. */
		bt_l2cap_chan_disconnect(chan);
		return;
	}

	/* The segment is handled: room for one more. */
	bt_l2cap_chan_give_credits(chan, 1);
}

static void connected(struct bt_l2cap_chan *chan)
{
	LOG_INF("Channel open: RX MTU %u MPS %u, TX MTU %u MPS %u",
		le_chan.rx.mtu, le_chan.rx.mps, le_chan.tx.mtu, le_chan.tx.mps);

	/* If the host asked for a download, send it now. */
	l2cap_send_start(&le_chan, STREAM_VIA_L2CAP_SEG);
}

static void disconnected(struct bt_l2cap_chan *chan)
{
	LOG_INF("Channel closed");
}

static const struct bt_l2cap_chan_ops chan_ops = {
	.seg_recv = seg_recv,
	.connected = connected,
	.disconnected = disconnected,
};

static int accept(struct bt_conn *conn, struct bt_l2cap_server *server,
		  struct bt_l2cap_chan **chan)
{
	if (le_chan.chan.conn) {
		return -ENOMEM; /* one channel at a time */
	}

	le_chan = (struct bt_l2cap_le_chan){
		.chan.ops = &chan_ops,
		.rx.mtu = RX_MTU,
		.rx.mps = RX_MPS,
	};

	/* Given before the channel is connected: the peer starts with these. */
	bt_l2cap_chan_give_credits(&le_chan.chan, RX_CREDITS);

	*chan = &le_chan.chan;
	return 0;
}

static struct bt_l2cap_server server = {
	.psm = PSM,
	.sec_level = BT_SECURITY_L1,
	.accept = accept,
};

int l2cap_seg_recv_init(void)
{
	return bt_l2cap_server_register(&server);
}
