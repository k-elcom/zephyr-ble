# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(ble_central_btn_led_service LANGUAGES C)

target_sources(app PRIVATE
	src/main.c
	src/scan.c
)

# Two variants of the GATT client, see README.md.
if(CONFIG_BT_GATT_AUTO_DISCOVER_CCC)
	target_sources(app PRIVATE src/btn_led_client_ad.c)
else()
	target_sources(app PRIVATE src/btn_led_client.c)
endif()
