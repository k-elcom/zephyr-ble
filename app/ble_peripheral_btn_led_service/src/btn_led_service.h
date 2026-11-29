/* SPDX-License-Identifier: Apache-2.0 */

#ifndef BTN_LED_SERVICE_H_
#define BTN_LED_SERVICE_H_

#include <stdint.h>

/* One bit per LED / button (bit n = LED / button n). */
#define BTN_LED_MASK 0x0f

struct btn_led_service_cb {
	/** Called after a write changed the LED state. */
	void (*led_changed)(uint8_t leds);
};

/** Register the application callback. */
void btn_led_service_init(const struct btn_led_service_cb *cb);

/** Store the new button state and notify subscribers if it changed. */
void btn_led_service_button_update(uint8_t buttons);

#endif /* BTN_LED_SERVICE_H_ */
