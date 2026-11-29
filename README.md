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
[west.yml](west.yml)).

> **Note:** this directory is based on the default Zephyr
> [example-application](https://github.com/zephyrproject-rtos/example-application)
> and still contains parts of that template (the sample app, `custom_plank`
> board, drivers, libraries, documentation boilerplate, etc.). They will be
> replaced by the BLE samples over time. The template description below is
> kept for reference.

## About the example-application template

The upstream template serves as a reference on how to structure Zephyr-based
applications. Some of the features it demonstrates are:

- Basic [Zephyr application][app_dev] skeleton
- [Zephyr workspace applications][workspace_app]
- [Zephyr modules][modules]
- [West T2 topology][west_t2]
- [Custom boards][board_porting]
- Custom [devicetree bindings][bindings]
- Out-of-tree [drivers][drivers]
- Out-of-tree libraries
- Example CI configuration (using GitHub Actions)
- Custom [west extension][west_ext]
- Custom [Zephyr runner][runner_ext]
- Doxygen and Sphinx documentation boilerplate

[app_dev]: https://docs.zephyrproject.org/latest/develop/application/index.html
[workspace_app]: https://docs.zephyrproject.org/latest/develop/application/index.html#zephyr-workspace-app
[modules]: https://docs.zephyrproject.org/latest/develop/modules.html
[west_t2]: https://docs.zephyrproject.org/latest/develop/west/workspaces.html#west-t2
[board_porting]: https://docs.zephyrproject.org/latest/guides/porting/board_porting.html
[bindings]: https://docs.zephyrproject.org/latest/guides/dts/bindings.html
[drivers]: https://docs.zephyrproject.org/latest/reference/drivers/index.html
[zephyr]: https://github.com/zephyrproject-rtos/zephyr
[west_ext]: https://docs.zephyrproject.org/latest/develop/west/extensions.html
[runner_ext]: https://docs.zephyrproject.org/latest/develop/modules.html#external-runners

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

To build the application, run the following command:

```shell
cd zephyr-meetup-ble
west build -b $BOARD app
```

where `$BOARD` is the target board, e.g. `nrf54l15dk/nrf54l15/cpuapp`.

You can use the `custom_plank` board found in this
repository. Note that Zephyr sample boards may be used if an
appropriate overlay is provided (see `app/boards`).

A sample debug configuration is also provided. To apply it, run the following
command:

```shell
west build -b $BOARD app -- -DEXTRA_CONF_FILE=debug.conf
```

Once you have built the application, run the following command to flash it:

```shell
west flash
```

### Testing

To execute Twister integration tests, run the following command:

```shell
west twister -T tests --integration
```

### Documentation

A minimal documentation setup is provided for Doxygen and Sphinx. To build the
documentation first change to the ``doc`` folder:

```shell
cd doc
```

Before continuing, check if you have Doxygen installed. It is recommended to
use the same Doxygen version used in [CI](.github/workflows/docs.yml). To
install Sphinx, make sure you have a Python installation in place and run:

```shell
pip install -r requirements.txt
```

API documentation (Doxygen) can be built using the following command:

```shell
doxygen
```

The output will be stored in the ``_build_doxygen`` folder. Similarly, the
Sphinx documentation (HTML) can be built using the following command:

```shell
make html
```

The output will be stored in the ``_build_sphinx`` folder. You may check for
other output formats other than HTML by running ``make help``.
