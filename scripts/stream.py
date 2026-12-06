#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Upload random data to app/ble_peripheral_stream and download it again.

The device's Stream service takes the configuration: write (op, via, size)
to Control, and the write response is the go-ahead. Then the data moves the
chosen way, and CRC holds the CRC32 of the last upload:

  gatt       GATT: write commands up, notifications down
  gatt-ack   GATT: write requests up, indications down (each acknowledged)
  l2cap      L2CAP channel, device receives with the recv API     (PSM 0x0080)
  l2cap-seg  L2CAP channel, device receives with the seg_recv API (PSM 0x0081)

GATT goes in chunks with a sequence number; L2CAP just streams. The L2CAP
ways use Linux kernel Bluetooth sockets: Linux only, Python 3.14 or newer.
"""

import argparse
import asyncio
import os
import socket
import struct
import sys
import time
import zlib

from bleak import BleakClient, BleakScanner
from bleak.exc import BleakError

CONTROL_UUID = "69ff0271-10f5-4673-a3ff-84d67eaf1aab"   # write: op, via, size
CRC_UUID = "69ff0272-10f5-4673-a3ff-84d67eaf1aab"       # read: CRC32 of the last upload
DATA_UUID = "69ff0274-10f5-4673-a3ff-84d67eaf1aab"      # write (without response), notify
DATA_ACK_UUID = "69ff0275-10f5-4673-a3ff-84d67eaf1aab"  # indicate

UPLOAD, DOWNLOAD = 1, 2
VIA = {"gatt": 1, "gatt-ack": 2, "l2cap": 3, "l2cap-seg": 4}
PSM = {"l2cap": 0x0080, "l2cap-seg": 0x0081}

SEQ = struct.Struct("<H")  # GATT chunk header: sequence number
L2CAP_RX_MTU = 2048        # largest SDU we take from the device
TIMEOUT = 10               # seconds


class TransferError(Exception):
    pass


class Progress:
    """One "Upload:  42% (54/128 KB)" line, then the time and speed."""

    def __init__(self, label, total):
        self.label = label
        self.total = total
        self.pct = -1
        self.start = time.perf_counter()

    def update(self, done):
        pct = done * 100 // self.total
        if pct != self.pct:
            self.pct = pct
            print(f"\r{self.label}: {pct:3d}% ({done // 1024}/{self.total // 1024} KB)",
                  end="", flush=True)

    def summary(self):
        secs = time.perf_counter() - self.start
        print(f"\n{self.label}: {self.total} B in {secs:.2f} s = "
              f"{self.total / 1024 / secs:.1f} KB/s")


async def find_device(args):
    if args.address:
        print(f"Scanning for {args.address}...")
        device = await BleakScanner.find_device_by_address(args.address)
    else:
        print(f'Scanning for "{args.name}"...')
        device = await BleakScanner.find_device_by_name(args.name)
    if device is None:
        raise TransferError("device not found")
    print(f"Found {device.name} ({device.address})")
    return device


async def control(client, op, via, size):
    """Announce a transfer. The write response is the device's go-ahead."""
    try:
        await client.write_gatt_char(CONTROL_UUID, struct.pack("<BBI", op, VIA[via], size),
                                     response=True)
    except BleakError as e:
        raise TransferError(f"device refused the transfer: {e}") from e


async def read_crc(client):
    (crc,) = struct.unpack("<I", await client.read_gatt_char(CRC_UUID))
    return crc


# GATT: chunks of ATT MTU - 3 bytes, each with a sequence number.

async def gatt_upload(client, data, ack):
    chunk = client.mtu_size - 3 - SEQ.size
    progress = Progress("Upload", len(data))
    for seq, off in enumerate(range(0, len(data), chunk)):
        # Without ack nothing confirms that a chunk arrived; with it, each
        # write waits for the device's answer.
        await client.write_gatt_char(DATA_UUID, SEQ.pack(seq & 0xFFFF) + data[off:off + chunk],
                                     response=ack)
        progress.update(min(off + chunk, len(data)))
    return progress


async def gatt_download(chunks, size, progress):
    data = bytearray()
    seq = 0
    while len(data) < size:
        msg = await asyncio.wait_for(chunks.get(), TIMEOUT)
        (got,) = SEQ.unpack_from(msg)
        if got != seq:
            raise TransferError(f"chunk {seq} lost (got {got})")
        seq = (seq + 1) & 0xFFFF
        data += msg[SEQ.size:]
        progress.update(len(data))
    progress.summary()
    return bytes(data)


# L2CAP: a channel, then just the data. Blocking sockets, run in a thread.

def l2cap_connect(device, psm):
    # BlueZ knows the address type; Zephyr uses a random static one by default.
    public = device.details.get("props", {}).get("AddressType") == "public"
    addr_type = socket.BDADDR_LE_PUBLIC if public else socket.BDADDR_LE_RANDOM

    sock = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_SEQPACKET, socket.BTPROTO_L2CAP)
    # Binding to an LE address makes this an LE CoC socket.
    sock.bind((socket.BDADDR_ANY, 0, 0, socket.BDADDR_LE_PUBLIC))
    sock.setsockopt(socket.SOL_BLUETOOTH, socket.BT_RCVMTU, struct.pack("<H", L2CAP_RX_MTU))
    sock.settimeout(TIMEOUT)
    # Goes over the link bleak already holds.
    sock.connect((device.address, psm, 0, addr_type))
    return sock


def l2cap_upload(device, psm, data):
    with l2cap_connect(device, psm) as sock:
        # The device's receive MTU: the largest SDU we may send.
        (mtu,) = struct.unpack("<H", sock.getsockopt(socket.SOL_BLUETOOTH, socket.BT_SNDMTU, 2))
        progress = Progress("Upload", len(data))
        # Each send() is one SDU; it blocks while the device has no credits left.
        for off in range(0, len(data), mtu):
            sock.send(data[off:off + mtu])
            progress.update(min(off + mtu, len(data)))
        # The device closes the channel once it has all the data.
        try:
            if sock.recv(L2CAP_RX_MTU):
                raise TransferError("unexpected data from the device")
        except ConnectionResetError:
            pass
        return progress


def l2cap_download(device, psm, size):
    with l2cap_connect(device, psm) as sock:
        data = bytearray()
        progress = Progress("Download", size)
        while len(data) < size:
            sdu = sock.recv(L2CAP_RX_MTU)
            if not sdu:
                raise TransferError("the device closed the channel")
            data += sdu
            progress.update(len(data))
        progress.summary()
        return bytes(data)  # leaving "with" closes the channel: we have it all


async def session(args, data):
    gatt = args.via in ("gatt", "gatt-ack")
    device = await find_device(args)

    async with BleakClient(device) as client:
        # On Linux, BlueZ reports the negotiated ATT MTU reliably only through
        # AcquireWrite (see bleak's mtu_size example); other OSes just know it.
        if type(client._backend).__name__ == "BleakClientBlueZDBus":
            await client._backend._acquire_mtu()
        print(f"ATT MTU {client.mtu_size} B, via {args.via}")

        chunks = asyncio.Queue()
        if gatt:
            # Downloads come as notifications, or as indications of Data ack.
            await client.start_notify(DATA_ACK_UUID if args.via == "gatt-ack" else DATA_UUID,
                                      lambda _, msg: chunks.put_nowait(bytes(msg)))

        await control(client, UPLOAD, args.via, len(data))
        if gatt:
            progress = await gatt_upload(client, data, args.via == "gatt-ack")
        else:
            progress = await asyncio.to_thread(l2cap_upload, device, PSM[args.via], data)
        # GATT: the device answers the read after all chunks before it.
        crc = await read_crc(client)
        progress.summary()
        if crc != zlib.crc32(data):
            raise TransferError(f"device CRC32 0x{crc:08x}, expected 0x{zlib.crc32(data):08x}")

        # GATT: the device starts sending as soon as it has the request.
        progress = Progress("Download", len(data))
        await control(client, DOWNLOAD, args.via, len(data))
        if gatt:
            back = await gatt_download(chunks, len(data), progress)
        else:
            back = await asyncio.to_thread(l2cap_download, device, PSM[args.via], len(data))
        if back != data or zlib.crc32(back) != crc:
            raise TransferError("the downloaded data differs")

    print(f"Verify: OK, CRC32 0x{crc:08x}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("via", choices=VIA, help="how to move the data")
    parser.add_argument("--name", default="BLE Stream",
                        help="device name to look for (default: %(default)s)")
    parser.add_argument("--address", help="device address, instead of the name")
    parser.add_argument("--size", type=int, default=128 * 1024,
                        help="bytes to upload and download (default: %(default)s)")
    args = parser.parse_args()

    try:
        asyncio.run(session(args, os.urandom(args.size)))
    except (TransferError, BleakError, TimeoutError, OSError) as e:
        sys.exit(f"\nError: {str(e) or type(e).__name__}")
    except KeyboardInterrupt:
        sys.exit("\nInterrupted")


if __name__ == "__main__":
    main()
