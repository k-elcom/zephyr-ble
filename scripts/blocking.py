#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Drive the blocking samples, which work on Zephyr 4.4 and misbehave on 4.5.

  phy        app/ble_peripheral_blocking_recv: each message on the L2CAP
             channel (PSM 0x0080) makes the device switch the PHY; it replies
             once the switch is done
  reconnect  app/ble_peripheral_blocking_disconnected: disconnect, connect
             again, and time how long the device takes to answer

The L2CAP channel uses Linux kernel Bluetooth sockets: Linux only, Python 3.14
or newer.
"""

import argparse
import asyncio
import errno
import socket
import sys
import time

from bleak import BleakClient, BleakScanner
from bleak.exc import BleakError

PSM = 0x0080
NAME = {
    "phy": "BLE Blocking Recv",
    "reconnect": "BLE Blocking Disconnected",
}
TIMEOUT = 5  # seconds to wait for an answer
# BlueZ still talks GATT for a moment after connecting. On Zephyr 4.4 data
# arriving while recv() waits stops the RX thread too, so let BlueZ finish.
SETTLE = 3   # seconds


class Stuck(Exception):
    def __init__(self):
        super().__init__(f"no answer within {TIMEOUT} s: the device's Bluetooth host is stuck")


async def find_device(args):
    if args.address:
        print(f"Scanning for {args.address}...")
        device = await BleakScanner.find_device_by_address(args.address)
    else:
        print(f'Scanning for "{args.name}"...')
        device = await BleakScanner.find_device_by_name(args.name)
    if device is None:
        raise BleakError("device not found")
    print(f"Found {device.name} ({device.address})")
    return device


def l2cap_connect(device, psm):
    # BlueZ knows the address type; Zephyr uses a random static one by default.
    public = device.details.get("props", {}).get("AddressType") == "public"
    addr_type = socket.BDADDR_LE_PUBLIC if public else socket.BDADDR_LE_RANDOM

    for attempt in range(2):
        sock = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_SEQPACKET, socket.BTPROTO_L2CAP)
        # Binding to an LE address makes this an LE CoC socket.
        sock.bind((socket.BDADDR_ANY, 0, 0, socket.BDADDR_LE_PUBLIC))
        sock.settimeout(TIMEOUT)
        try:
            # Goes over the link bleak already holds.
            sock.connect((device.address, psm, 0, addr_type))
            return sock
        except OSError as e:
            sock.close()
            # BlueZ sometimes refuses the first channel after a reflash.
            if attempt or e.errno != errno.ENOSYS:
                raise
    return None


def exchange(sock, count):
    for _ in range(count):
        try:
            # Both block while the device does not answer: send() for lack
            # of credits, recv() for lack of a reply.
            sock.send(b"switch")
            reply = sock.recv(64)
        except TimeoutError:
            raise Stuck() from None
        print(f"Sent 'switch', reply {reply.decode()!r}")


async def phy(device, count):
    async with BleakClient(device):
        await asyncio.sleep(SETTLE)
        with await asyncio.to_thread(l2cap_connect, device, PSM) as sock:
            await asyncio.to_thread(exchange, sock, count)


async def reconnect(device):
    async with BleakClient(device):
        print("Connected; disconnecting")
    # The device advertises fast for 10 s, waiting for us to come back.
    start = time.perf_counter()
    async with BleakClient(device, timeout=30):
        secs = time.perf_counter() - start
    print(f"Connected again, the device answered after {secs:.1f} s")


async def session(args):
    device = await find_device(args)
    if args.what == "phy":
        await phy(device, args.count)
    else:
        await reconnect(device)
    print("OK")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("what", choices=NAME, help="which sample to drive")
    parser.add_argument("--name", help="device name to look for (default: the sample's)")
    parser.add_argument("--address", help="device address, instead of the name")
    parser.add_argument("--count", type=int, default=3,
                        help="phy: messages to send (default: %(default)s)")
    args = parser.parse_args()
    args.name = args.name or NAME[args.what]

    try:
        asyncio.run(session(args))
    except (Stuck, BleakError, TimeoutError, OSError) as e:
        sys.exit(f"Error: {str(e) or type(e).__name__}")
    except KeyboardInterrupt:
        sys.exit("Interrupted")


if __name__ == "__main__":
    main()
