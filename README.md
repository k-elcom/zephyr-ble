# Zephyr BLE Samples

Simple Bluetooth LE samples built on the generic Zephyr BLE stack API. They
accompany a "BLE in Zephyr" presentation and are meant to be small, easy to
read and easy to port. All applications are prepared for the
[nRF54L15 DK](https://docs.zephyrproject.org/latest/boards/nordic/nrf54l15dk/doc/index.html)
(`nrf54l15dk/nrf54l15/cpuapp`), but only use the base Zephyr Bluetooth API, so
they can be moved to any other board supported by Zephyr. They build on clean
(upstream) Zephyr, and are intended to be easy to move to the nRF Connect SDK
(NCS) as well; a separate `west-ncs.yml` manifest is planned for that purpose.

This repository is pinned to the Zephyr 4.4 release line (see
[west.yml](west.yml)). [west-4.5.yml](west-4.5.yml) builds the same samples
against Zephyr 4.5, for comparison (see [Zephyr 4.5](#zephyr-45)).

## Getting Started

Before getting started, make sure you have a proper Zephyr development
environment. Follow the official
[Zephyr Getting Started Guide](https://docs.zephyrproject.org/latest/develop/getting_started/index.html).

### Initialization

The first step is to initialize the workspace folder (``my-workspace``) where
the ``zephyr-meetup-ble`` repository and all Zephyr modules will be cloned. Run
the following command:

```shell
# initialize my-workspace for zephyr-meetup-ble (main branch)
west init -m https://github.com/k-elcom/zephyr-meetup-ble --mr main my-workspace
# update Zephyr modules
cd my-workspace
west update
```

### Building and running

Applications live in `app/<name>/`. Run the commands from the west topdir
(the directory containing `zephyr-meetup-ble/`), with the Python venv active.

| Application | Description |
|-------------|-------------|
| `ble_peripheral_btn_led_service` | Peripheral with a custom GATT service: buttons (read + notify) and LEDs (read + write). See its [README](app/ble_peripheral_btn_led_service/README.md). |
| `ble_central_btn_led_service` | Central for the service above: scans, connects, discovers, subscribes; its buttons drive the peripheral's LEDs and vice versa. See its [README](app/ble_central_btn_led_service/README.md). |
| `ble_peripheral_stream` | Takes up to 128 KB into RAM and sends it back, over GATT (chunks with sequence numbers, optionally acknowledged) or an L2CAP CoC (the data just streamed; standard `recv` or `seg_recv` API), chosen at runtime through a control characteristic; a CRC characteristic checks the upload. Host script in [scripts/](scripts/). See its [README](app/ble_peripheral_stream/README.md). |
| `ble_peripheral_blocking_recv` | Trap for Zephyr 4.4 → 4.5, bad practice on purpose: an L2CAP channel's `recv()` waits for a PHY update. Works on 4.4, hangs on 4.5, where `recv()` runs in the Bluetooth RX thread. See its [README](app/ble_peripheral_blocking_recv/README.md). |
| `ble_peripheral_blocking_disconnected` | Trap for Zephyr 4.4 → 4.5, bad practice on purpose: `disconnected()` waits for the peer to reconnect. Works on 4.4; on 4.5, where `disconnected()` runs in the Bluetooth RX thread, the wait always runs out. See its [README](app/ble_peripheral_blocking_disconnected/README.md). |

```shell
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_peripheral_btn_led_service -p auto
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_central_btn_led_service -p auto
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_peripheral_stream -p auto
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_peripheral_blocking_recv -p auto
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_peripheral_blocking_disconnected -p auto
```

The blocking samples are there to be built on Zephyr 4.5 as well, with the same
commands (see [Zephyr 4.5](#zephyr-45)).

`nrf54l15dk/nrf54l15/cpuapp` is the primary target; any board with `sw0..sw3`
and `led0..led3` devicetree aliases works.

Build options:

- `ble_peripheral_btn_led_service`: none.
- `ble_central_btn_led_service`: `-DCONFIG_BT_GATT_AUTO_DISCOVER_CCC=y` builds
  the client variant where the stack discovers the CCC descriptor
  (`src/btn_led_client_ad.c` instead of `src/btn_led_client.c`):

  ```shell
  west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_central_btn_led_service -p auto \
  	-- -DCONFIG_BT_GATT_AUTO_DISCOVER_CCC=y
  ```
- `ble_peripheral_stream`: none; one build offers every transfer method.
- `ble_peripheral_blocking_recv`: none.
- `ble_peripheral_blocking_disconnected`: none.

Once built, flash it with:

```shell
west flash
```

### Host scripts

[scripts/](scripts/) holds the PC side of the samples.

`stream.py`, for `ble_peripheral_stream`, uploads random data, downloads it again, verifies it, and prints
the progress, time and KB/s of each direction. Install the dependencies once
(with the venv active), then pick the transfer method:

```shell
pip install -r zephyr-meetup-ble/scripts/requirements.txt
python zephyr-meetup-ble/scripts/stream.py gatt       # write commands, notifications
python zephyr-meetup-ble/scripts/stream.py gatt-ack   # write requests, indications
python zephyr-meetup-ble/scripts/stream.py l2cap      # L2CAP CoC, device uses the recv API
python zephyr-meetup-ble/scripts/stream.py l2cap-seg  # L2CAP CoC, device uses the seg_recv API
```

Options: `--name` (default "BLE Stream"), `--address`, `--size` (default
131072). It uses [bleak](https://github.com/hbldh/bleak); the L2CAP methods
use Linux kernel Bluetooth sockets and need Linux and Python 3.14 or newer.

`blocking.py` drives the two blocking samples, and reports whether the device
answered:

```shell
python zephyr-meetup-ble/scripts/blocking.py phy        # ble_peripheral_blocking_recv
python zephyr-meetup-ble/scripts/blocking.py reconnect  # ble_peripheral_blocking_disconnected
```

Options: `--name` (default: the sample's device name), `--address`, `--count`
(`phy`: messages to send, default 3). `phy` uses an L2CAP channel, so it needs
Linux and Python 3.14 or newer.

### Zephyr 4.5

To build the samples against Zephyr 4.5, set up a second workspace from
[west-4.5.yml](west-4.5.yml), and build there:

```shell
west init -m https://github.com/k-elcom/zephyr-meetup-ble --mr main --mf west-4.5.yml my-workspace-4.5
cd my-workspace-4.5
west update
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/<name> -p auto
```

The commands are the same as on 4.4. The main pin stays 4.4; 4.5 is there to
compare.

### Build check (CI)

CI builds every application and variant for the nRF54L15 DK with Twister, on
Zephyr 4.4 and on Zephyr 4.5. To run the same check locally, from the topdir
of each workspace:

```shell
west twister -T zephyr-meetup-ble/app --integration
```
