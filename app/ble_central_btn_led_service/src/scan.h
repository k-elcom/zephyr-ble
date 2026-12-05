/* SPDX-License-Identifier: Apache-2.0 */

#ifndef SCAN_H_
#define SCAN_H_

/**
 * Scan for the button/LED service and connect to the first device advertising
 * it (restarts automatically after disconnect).
 */
int scan_start(void);

#endif /* SCAN_H_ */
