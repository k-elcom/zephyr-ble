# BLE central: button / LED client

Central counterpart of
[ble_peripheral_btn_led_service](../ble_peripheral_btn_led_service/README.md).
It finds the peripheral, connects, and cross-drives the two boards:

- buttons on the **peripheral** light the LEDs on the **central**
  (GATT notifications),
- buttons on the **central** light the LEDs on the **peripheral**
  (GATT write requests).

The sample is self-contained: [src/uuid.h](src/uuid.h) is a copy of the
peripheral's UUIDs.

## Flow

Every step is logged on the console.

| Step | Code | What happens |
|------|------|--------------|
| Scan | [src/scan.c](src/scan.c) | Passive scan, connectable advertising (`ADV_IND`) with the service UUID in the advertising data. |
| Connect | [src/scan.c](src/scan.c) | Stop scanning, `bt_conn_le_create()`. Scanning restarts when the connection object is recycled (after disconnect or a failed connect). |
| Discover | [src/btn_led_client.c](src/btn_led_client.c) | Primary service by UUID → characteristics in its handle range → CCC descriptor of the button characteristic. |
| Subscribe | [src/btn_led_client.c](src/btn_led_client.c) | Write `notify` to the CCC; each notification sets the local LEDs. |
| Write | [src/btn_led_client.c](src/btn_led_client.c) | Local button changes are written to the LED characteristic, one write request at a time. |

[src/main.c](src/main.c) holds the hardware part only (buttons, LEDs), the
same way as in the peripheral.

## Two variants of the client

| File | CCC lookup |
|------|------------|
| [src/btn_led_client.c](src/btn_led_client.c) | Explicit third discovery step (default build). |
| [src/btn_led_client_ad.c](src/btn_led_client_ad.c) | The stack discovers the CCC while subscribing (`BT_GATT_AUTO_DISCOVER_CCC_HANDLE`), selected by `CONFIG_BT_GATT_AUTO_DISCOVER_CCC=y`. |

## Build

From the west topdir:

```shell
# Explicit CCC discovery
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_central_btn_led_service -p auto

# CCC discovered by the stack
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_central_btn_led_service -p auto \
	-- -DCONFIG_BT_GATT_AUTO_DISCOVER_CCC=y

west flash
```

## Test

Flash the peripheral on one DK and this sample on another. The central
console shows the scan hit, the connection, the discovered handles and the
subscription. Then press buttons on either board and watch the LEDs on the
other one. Reset the peripheral: the central scans and connects again.
