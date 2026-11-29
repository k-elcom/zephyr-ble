# BLE peripheral: button / LED service

Minimal connectable peripheral with one custom GATT service. All UUIDs are
in [src/uuid.h](src/uuid.h).

## GATT

All values are one `uint8_t` bitmask (bit n = button / LED n, 4 of each).

| Characteristic | UUID (first group) | Properties | Behaviour |
|----------------|--------------------|------------|-----------|
| Button state   | `dfaff501-...`     | read, notify | Read returns the cached state; notified on every change. |
| LED            | `dfaff502-...`     | read, write  | Read returns the current LED state; write sets the LEDs to the given value. |

The service UUID is `dfaff500-6ad7-4572-875a-3e03eb077d9d`.

## Advertising

The service UUID goes in the advertising data, the device name
(`CONFIG_BT_DEVICE_NAME` in `prj.conf`) in the scan response. See the comment in
[src/adv.c](src/adv.c) for why.

## Build

From the west topdir:

```shell
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_peripheral_btn_led_service -p auto
west flash
```

## Test

Connect with nRF Connect (or similar), enable notifications on the button
characteristic and press the DK buttons; write e.g. `0x05` to the LED
characteristic to light LEDs 0 and 2.
