# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(ble_peripheral_blocking_recv LANGUAGES C)

target_sources(app PRIVATE
	src/main.c
	src/adv.c
	# The trap: an L2CAP channel whose recv() waits, see README.md.
	src/recv_phy.c
)
