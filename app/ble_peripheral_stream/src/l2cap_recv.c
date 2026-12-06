/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/l2cap.h>
#include <zephyr/logging/log.h>
#include <zephyr/net_buf.h>

#include "stream.h"
#include "transfer.h"

LOG_MODULE_REGISTER(l2cap_recv, LOG_LEVEL_INF);

/*
 * Data transfer over an L2CAP connection-oriented channel, received with the
 * standard API: the stack collects the segments of an SDU into a buffer from
 * alloc_buf() and calls recv() with the complete SDU.
 *
 * The channel does what GATT leaves to the application: it splits SDUs into
 * segments of one radio packet, and credit-based flow control holds the
 * sender back while the receiver has no room. So the data is just streamed:
 * no chunks, no sequence numbers. The device closes the channel when all of
 * it is in.
 *
 * The stack gives credits one SDU at a time: one for its first segment, the
 * rest once that is in, and the next one when recv() returns. Each SDU costs
 * a credit round trip, so large SDUs are faster.
 */

/* Fixed PSM from the dynamic range (0x0080-0x00ff): the host knows where to connect. */
#define PSM 0x0080

/*
 * Largest SDU: 64 segments. A segment fills one 251-byte radio packet
 * (MPS 247), and the first one also carries the 2-byte SDU length, so with
 * an MTU of n * MPS - 2 every segment is a full packet.
 */
#define RX_MTU (64 * BT_L2CAP_RX_MTU - BT_L2CAP_SDU_HDR_SIZE)

/* One SDU buffer is enough: recv() is done with it before the peer gets the next credit. */
NET_BUF_POOL_FIXED_DEFINE(rx_pool, 1, RX_MTU, sizeof(uint16_t), NULL);

static struct bt_l2cap_le_chan le_chan;

/* Called by the stack for the first segment of every SDU. */
static struct net_buf *alloc_buf(struct bt_l2cap_chan *chan)
{
	return net_buf_alloc(&rx_pool, K_NO_WAIT);
}

/*
 * A complete SDU. Zephyr 4.4 calls it from the system workqueue, 4.5 from the
 * Bluetooth RX thread: no blocking in either.
 */
static int recv(struct bt_l2cap_chan *chan, struct net_buf *buf)
{
	if (stream_received(STREAM_VIA_L2CAP, buf->data, buf->len) <= 0) {
		/* All data is in, or an error: closing tells the host. */
		bt_l2cap_chan_disconnect(chan);
	}
	return 0; /* done with buf: the stack frees it and gives the next credit */
}

static void connected(struct bt_l2cap_chan *chan)
{
	LOG_INF("Channel open: RX MTU %u MPS %u, TX MTU %u MPS %u",
		le_chan.rx.mtu, le_chan.rx.mps, le_chan.tx.mtu, le_chan.tx.mps);

	/* If the host asked for a download, send it now. */
	l2cap_send_start(&le_chan, STREAM_VIA_L2CAP);
}

static void disconnected(struct bt_l2cap_chan *chan)
{
	LOG_INF("Channel closed");
}

static const struct bt_l2cap_chan_ops chan_ops = {
	.alloc_buf = alloc_buf,
	.recv = recv,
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
	};

	*chan = &le_chan.chan;
	return 0;
}

static struct bt_l2cap_server server = {
	.psm = PSM,
	.sec_level = BT_SECURITY_L1,
	.accept = accept,
};

int l2cap_recv_init(void)
{
	return bt_l2cap_server_register(&server);
}
