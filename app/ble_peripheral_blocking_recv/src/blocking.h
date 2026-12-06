/* SPDX-License-Identifier: Apache-2.0 */

#ifndef BLOCKING_H_
#define BLOCKING_H_

#include <zephyr/kernel.h>

/* The thread a callback runs in: what changed between Zephyr 4.4 and 4.5. */
#define CURRENT_THREAD() k_thread_name_get(k_current_get())

/* Register the L2CAP server (src/recv_phy.c). */
int recv_phy_init(void);

#endif /* BLOCKING_H_ */
