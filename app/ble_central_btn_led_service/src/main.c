/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/logging/log.h>

#include "scan.h"
#include "btn_led_client.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

#define BTN(n) GPIO_DT_SPEC_GET(DT_ALIAS(sw##n), gpios)
#define LED(n) GPIO_DT_SPEC_GET(DT_ALIAS(led##n), gpios)

static const struct gpio_dt_spec buttons[] = { BTN(0), BTN(1), BTN(2), BTN(3) };
static const struct gpio_dt_spec leds[] = { LED(0), LED(1), LED(2), LED(3) };

static struct gpio_callback btn_cb_data[ARRAY_SIZE(buttons)];

/* Local buttons drive the LEDs of the server. */
static void btn_work_handler(struct k_work *work)
{
	uint8_t state = 0;

	for (int i = 0; i < ARRAY_SIZE(buttons); i++) {
		if (gpio_pin_get_dt(&buttons[i]) > 0) {
			state |= BIT(i);
		}
	}
	btn_led_client_led_write(state);
}

static K_WORK_DEFINE(btn_work, btn_work_handler);

/* ISR context: only defer the work, GATT calls are not allowed from here. */
static void btn_isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	k_work_submit(&btn_work);
}

/* The buttons of the server drive the local LEDs. */
static void remote_button_changed(uint8_t state)
{
	for (int i = 0; i < ARRAY_SIZE(leds); i++) {
		gpio_pin_set_dt(&leds[i], (state >> i) & 1);
	}
}

static const struct btn_led_client_cb cli_cb = {
	.button_changed = remote_button_changed,
};

static int io_init(void)
{
	for (int i = 0; i < ARRAY_SIZE(leds); i++) {
		if (!gpio_is_ready_dt(&leds[i]) ||
		    gpio_pin_configure_dt(&leds[i], GPIO_OUTPUT_INACTIVE)) {
			return -ENODEV;
		}
	}

	for (int i = 0; i < ARRAY_SIZE(buttons); i++) {
		if (!gpio_is_ready_dt(&buttons[i]) ||
		    gpio_pin_configure_dt(&buttons[i], GPIO_INPUT) ||
		    gpio_pin_interrupt_configure_dt(&buttons[i], GPIO_INT_EDGE_BOTH)) {
			return -ENODEV;
		}
		gpio_init_callback(&btn_cb_data[i], btn_isr, BIT(buttons[i].pin));
		gpio_add_callback(buttons[i].port, &btn_cb_data[i]);
	}
	return 0;
}

int main(void)
{
	int err;

	err = io_init();
	if (err) {
		LOG_ERR("GPIO init failed (err %d)", err);
		return 0;
	}

	btn_led_client_init(&cli_cb);

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth init failed (err %d)", err);
		return 0;
	}

	scan_start();
	return 0;
}
