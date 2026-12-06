# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(ble_peripheral_stream LANGUAGES C)

target_sources(app PRIVATE
	src/main.c
	src/adv.c
	# The Stream service: configuration, data, checks.
	src/stream.c
	# The transports, one file each, see README.md.
	src/gatt_transfer.c
	src/l2cap_recv.c
	src/l2cap_seg_recv.c
	src/l2cap_send.c
)
