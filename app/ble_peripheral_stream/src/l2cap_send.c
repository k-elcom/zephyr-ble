/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/l2cap.h>
#include <zephyr/kernel.h>
#include <zephyr/net_buf.h>

#include "stream.h"
#include "transfer.h"

/*
 * Download over an L2CAP channel. Sending is the same whatever API receives
 * on the channel (l2cap_recv.c, l2cap_seg_recv.c): the data goes in SDUs,
 * the stack splits them into segments and sends one per credit the peer
 * gives. The host closes the channel once it has all the data.
 */

/* Largest SDU we send. */
#define TX_MTU 2048

/* Sending waits for a free buffer: they come back once the peer took the SDU. */
NET_BUF_POOL_FIXED_DEFINE(tx_pool, 2, BT_L2CAP_SDU_BUF_SIZE(TX_MTU),
			  CONFIG_BT_CONN_TX_USER_DATA_SIZE, NULL);

static struct bt_l2cap_le_chan *send_chan;
static enum stream_via send_via;
static K_SEM_DEFINE(send_sem, 0, 1);

void l2cap_send_start(struct bt_l2cap_le_chan *chan, enum stream_via via)
{
	send_chan = chan;
	send_via = via;
	k_sem_give(&send_sem);
}

/*
 * Largest SDU that fills all of its segments: like the receive MTU in
 * l2cap_recv.c, rounded down to the peer's MPS.
 */
static uint16_t sdu_len(const struct bt_l2cap_le_chan *chan)
{
	uint16_t len = MIN(chan->tx.mtu, TX_MTU) + BT_L2CAP_SDU_HDR_SIZE;

	if (len > chan->tx.mps) {
		len -= len % chan->tx.mps;
	}
	return len - BT_L2CAP_SDU_HDR_SIZE;
}

/* Waiting for buffers is not allowed in the Bluetooth RX thread: send from here. */
static void sender(void *p1, void *p2, void *p3)
{
	for (;;) {
		const uint8_t *data;
		uint32_t size;
		uint16_t mtu;
		int err = 0;

		/* Woken up every time a channel opens, for an upload too. */
		k_sem_take(&send_sem, K_FOREVER);

		/*
		 * Only a download announced over this channel's way (Control
		 * op 2) gives data to send. Otherwise this returns 0: the
		 * channel was opened for an upload, so the loop below does
		 * nothing and the thread waits for the next channel.
		 */
		size = stream_read_start(send_via, &data);
		mtu = sdu_len(send_chan);

		/* Just stream the data. */
		for (uint32_t off = 0; off < size && !err; off += mtu) {
			struct net_buf *buf = net_buf_alloc(&tx_pool, K_FOREVER);

			net_buf_reserve(buf, BT_L2CAP_SDU_CHAN_SEND_RESERVE);
			net_buf_add_mem(buf, &data[off], MIN(mtu, size - off));
			err = bt_l2cap_chan_send(&send_chan->chan, buf);
			if (err) {
				net_buf_unref(buf);
			}
		}

		if (size) {
			stream_read_done(err);
		}
	}
}

K_THREAD_DEFINE(l2cap_sender, 1024, sender, NULL, NULL, NULL, 7, 0, 0);
