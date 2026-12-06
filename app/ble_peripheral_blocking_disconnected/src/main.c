/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "adv.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

/*
 * The trap: after a disconnection, the peer gets 10 s of fast advertising to
 * come back, then the device advertises slowly to save power. disconnected()
 * waits for the reconnection itself.
 *
 * A new connection is reported to connected() from the Bluetooth RX thread.
 * - Zephyr 4.4 calls disconnected() from the system workqueue: the RX thread
 *   reports the reconnection, and the wait ends at once. It works.
 * - Zephyr 4.5 calls disconnected() from the RX thread itself: the new
 *   connection waits in the RX queue behind disconnected(). The wait always
 *   runs out; only then does connected() learn about the peer, 10 s late.
 */

#define COME_BACK_TIME K_SECONDS(10)

/* The thread a callback runs in: what changed between Zephyr 4.4 and 4.5. */
#define CURRENT_THREAD() k_thread_name_get(k_current_get())

static K_SEM_DEFINE(back, 0, 1);

static void connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		return;
	}
	LOG_INF("Connected, in %s", CURRENT_THREAD());
	k_sem_give(&back);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	LOG_INF("Disconnected (reason 0x%02x), in %s", reason, CURRENT_THREAD());

	/* Advertise fast, and wait for the peer to come back... */
	k_sem_reset(&back);
	adv_start(true);
	if (k_sem_take(&back, COME_BACK_TIME) == 0) {
		LOG_INF("The peer is back");
		return;
	}

	/* ...or save power. */
	LOG_WRN("Nobody came back within 10 s");
	adv_start(false);
}

BT_CONN_CB_DEFINE(link_cb) = {
	.connected = connected,
	.disconnected = disconnected,
};

int main(void)
{
	int err;

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth init failed (err %d)", err);
		return 0;
	}

	adv_start(true);
	return 0;
}
