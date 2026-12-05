/* SPDX-License-Identifier: Apache-2.0 */

#ifndef BTN_LED_CLIENT_H_
#define BTN_LED_CLIENT_H_

#include <stdint.h>

/* One bit per LED / button (bit n = LED / button n). */
#define BTN_LED_MASK 0x0f

struct btn_led_client_cb {
	/** Called when the server notified a new button state. */
	void (*button_changed)(uint8_t buttons);
};

/** Register the application callback. */
void btn_led_client_init(const struct btn_led_client_cb *cb);

/** Write the LED state to the server if it changed (once connected). */
void btn_led_client_led_write(uint8_t leds);

#endif /* BTN_LED_CLIENT_H_ */
