/* SPDX-License-Identifier: Apache-2.0 */

#ifndef ADV_H_
#define ADV_H_

#include <stdbool.h>

/** (Re)start connectable advertising, fast (100 ms) or slow (1 s). */
int adv_start(bool fast);

#endif /* ADV_H_ */
