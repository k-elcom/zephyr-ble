/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/l2cap.h>
#include <zephyr/logging/log.h>
#include <zephyr/net_buf.h>

#include "blocking.h"

LOG_MODULE_REGISTER(recv_phy, LOG_LEVEL_INF);

/*
 * The trap: each message on the channel asks the device to switch the link
 * to the other PHY (1M <-> 2M). recv() starts the switch, waits until it is
 * done, and replies with the new PHY.
 *
 * The controller reports the switch with an HCI event, which the host
 * processes in the Bluetooth RX thread.
 * - Zephyr 4.4 calls recv() from the system workqueue: the RX thread reports
 *   the switch, and recv() replies. It works.
 * - Zephyr 4.5 calls recv() from the RX thread itself: the event waits in the
 *   RX queue behind recv(), which waits for the event. No reply ever comes,
 *   and the Bluetooth host is stuck for good.
 */

#define PSM 0x0080

/* One reply at a time: "PHY 1M" or "PHY 2M". */
NET_BUF_POOL_FIXED_DEFINE(tx_pool, 1, BT_L2CAP_SDU_BUF_SIZE(8),
			  CONFIG_BT_CONN_TX_USER_DATA_SIZE, NULL);

static uint8_t wanted_phy; /* BT_GAP_LE_PHY_*, 0 when not waiting */
static K_SEM_DEFINE(phy_switched, 0, 1);

/* The PHY changed: called in the Bluetooth RX thread. */
static void phy_updated(struct bt_conn *conn, struct bt_conn_le_phy_info *phy)
{
	LOG_INF("PHY updated to %uM, in %s", phy->tx_phy, CURRENT_THREAD());
	if (phy->tx_phy == wanted_phy) {
		k_sem_give(&phy_switched);
	}
}

BT_CONN_CB_DEFINE(phy_cb) = {
	.le_phy_updated = phy_updated,
};

static uint8_t current_phy(struct bt_conn *conn)
{
	struct bt_conn_info info;

	return bt_conn_get_info(conn, &info) ? BT_GAP_LE_PHY_1M : info.le.phy->tx_phy;
}

static int recv(struct bt_l2cap_chan *chan, struct net_buf *buf)
{
	struct net_buf *reply;

	LOG_INF("recv() %u B, in %s", buf->len, CURRENT_THREAD());

	/* Switch to the other PHY... */
	wanted_phy = current_phy(chan->conn) == BT_GAP_LE_PHY_2M ? BT_GAP_LE_PHY_1M
								  : BT_GAP_LE_PHY_2M;
	if (bt_conn_le_phy_update(chan->conn, wanted_phy == BT_GAP_LE_PHY_2M ?
						  BT_CONN_LE_PHY_PARAM_2M :
						  BT_CONN_LE_PHY_PARAM_1M)) {
		LOG_WRN("PHY update failed");
		return 0;
	}

	/* ...and wait until it is done. */
	LOG_INF("Waiting for the switch to %uM", wanted_phy);
	k_sem_take(&phy_switched, K_FOREVER);
	wanted_phy = 0;
	LOG_INF("PHY switched");

	/* Reply on the channel. */
	reply = net_buf_alloc(&tx_pool, K_NO_WAIT);
	if (!reply) {
		return 0;
	}
	net_buf_reserve(reply, BT_L2CAP_SDU_CHAN_SEND_RESERVE);
	net_buf_add_mem(reply, current_phy(chan->conn) == BT_GAP_LE_PHY_2M ? "PHY 2M" : "PHY 1M",
			6);
	if (bt_l2cap_chan_send(chan, reply)) {
		net_buf_unref(reply);
	}

	return 0;
}

static const struct bt_l2cap_chan_ops chan_ops = {
	.recv = recv,
};

static struct bt_l2cap_le_chan le_chan;

static int accept(struct bt_conn *conn, struct bt_l2cap_server *server,
		  struct bt_l2cap_chan **chan)
{
	if (le_chan.chan.conn) {
		return -ENOMEM; /* one channel at a time */
	}

	le_chan = (struct bt_l2cap_le_chan){ .chan.ops = &chan_ops };
	*chan = &le_chan.chan;
	return 0;
}

static struct bt_l2cap_server server = {
	.psm = PSM,
	.sec_level = BT_SECURITY_L1,
	.accept = accept,
};

int recv_phy_init(void)
{
	return bt_l2cap_server_register(&server);
}
