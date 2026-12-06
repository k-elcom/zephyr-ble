# BLE peripheral: data stream over GATT or L2CAP CoC

Takes up to 128 KB from a host into RAM (upload) and sends it back on request
(download). One build offers four ways to move the data, and the host picks one
for each transfer:

| Way (`via`) | File | How the data moves |
|-------------|------|--------------------|
| GATT | [src/gatt_transfer.c](src/gatt_transfer.c) | Chunks with a sequence number: write commands up, notifications down. |
| GATT acknowledged | [src/gatt_transfer.c](src/gatt_transfer.c) | The same chunks as write requests up, indications down: each one confirmed. |
| L2CAP, `recv` API | [src/l2cap_recv.c](src/l2cap_recv.c), [src/l2cap_send.c](src/l2cap_send.c) | The data just streamed over a channel (PSM `0x0080`); the device receives complete SDUs. |
| L2CAP, `seg_recv` API | [src/l2cap_seg_recv.c](src/l2cap_seg_recv.c), [src/l2cap_send.c](src/l2cap_send.c) | The same over PSM `0x0081`; the device receives segments and gives credits in advance. |

The transport files only move bytes. Everything else is shared:

- [src/stream.c](src/stream.c): the Stream service (configuration and check), the data in RAM, and the bookkeeping.
- [src/adv.c](src/adv.c): advertising.
- [src/main.c](src/main.c): link setup.

The host side is [scripts/stream.py](../../scripts/stream.py) at the top of the
repository.

## Stream service

The Stream service (`69ff0270-10f5-4673-a3ff-84d67eaf1aab`, primary) is always
used, whatever way the data takes:

| Characteristic | UUID | Properties | Value |
|----------------|------|------------|-------|
| Control | `69ff0271-…` | write | `u8 op, u8 via, u32 size`, little-endian |
| CRC | `69ff0272-…` | read | `u32` CRC32 (IEEE, as `zlib.crc32`) of the last complete upload; 0 until it is complete |

It also includes the GATT transfer service (below).

- `op`: 1 upload (host → device), 2 download (device → host).
- `via`: 1 GATT, 2 GATT acknowledged, 3 L2CAP `recv`, 4 L2CAP `seg_recv`.
- `size`: up to 131072 bytes for an upload. A download sends back the first
  `size` bytes of the last upload.

The write response is the go-ahead. The device refuses a transfer with an ATT
error:

- Invalid Attribute Value Length: Control is not 6 bytes;
- Value Not Allowed: unknown `op` or `via`, or a bad `size`;
- Procedure Already in Progress: a download is still being sent.

A new upload replaces the old data at once, so CRC reads 0 until it is complete.

## GATT transfer service

The GATT transfer service (`69ff0273-…`) is a **secondary** service: it is
found through the include in the Stream service, and it lives in a file of its
own.

| Characteristic | UUID | Properties | Use |
|----------------|------|------------|-----|
| Data | `69ff0274-…` | write, write without response, notify | Upload (write commands, or write requests when acknowledged); download (notifications) |
| Data ack | `69ff0275-…` | indicate | Download, acknowledged |

Each value is one chunk: a `u16` sequence number (from 0, little-endian), then
up to ATT MTU − 5 bytes of data (242 with the 247-byte MTU used here).

The device tells the two upload ways apart by the ATT opcode: a write command
is plain GATT, a write request acknowledged. Indications have a characteristic
of their own because BlueZ subscribes to notifications when a characteristic
offers both.

## L2CAP transfer

The host opens a channel to PSM `0x0080` (`recv`) or `0x0081` (`seg_recv`),
then streams the data. There are no chunk headers and no sequence numbers.

## Flows

```
Upload, GATT:   Control(1, via, size) ──▶ ◀── write response
                Data(0, …), Data(1, …), … ──▶       (acknowledged: ◀── response to each)
                read CRC ──▶              ◀── crc32   (answered after all chunks)

Upload, L2CAP:  Control(1, via, size) ──▶ ◀── write response
                open channel, size bytes ──▶
                                          ◀── channel closed by the device: all in
                read CRC ──▶              ◀── crc32

Download, GATT:  Control(2, via, size) ──▶ ◀── Data(0, …), Data(1, …), …
                                               (acknowledged: Data ack, each one confirmed)

Download, L2CAP: Control(2, via, size) ──▶ ◀── write response
                 open channel              ◀── size bytes
                 close the channel: all in
```

Whoever receives knows the size and closes the channel when it has everything.

- **Device receives (upload):** closing the channel tells the host that all
  data arrived; the host then reads CRC. ATT is a different channel, so
  reading CRC right after sending would not wait for the data still on its way.
- **Host receives (download):** it closes the channel itself. If the device
  closed it right after queuing the last SDU, its disconnect request (which
  needs no credits) could overtake data still waiting for credits.

A GATT upload needs no end message. The device handles ATT PDUs in order, so
it answers the CRC read only after all the chunks sent before it.

## Why the transfers differ

GATT is made for exchanging small values, not for streaming:

- a value carries at most ATT MTU − 3 bytes;
- write commands and notifications are not acknowledged, and host stacks may
  drop them when their queues are full;
- nothing tells the sender whether the receiving application keeps up.

So [src/gatt_transfer.c](src/gatt_transfer.c) cuts the data into chunks with
sequence numbers, and a gap aborts the upload (CRC then stays 0). The
acknowledged way is safe, but it pays a round trip for every chunk.

An L2CAP connection-oriented channel already provides what a stream needs:

- the stack splits SDUs into segments of one radio packet each;
- credit-based flow control holds the sender back while the receiver has no room;
- SDUs arrive complete and in order.

So the L2CAP files just stream the data. They differ in how the device takes it in:

- **`recv` (standard API)**, [src/l2cap_recv.c](src/l2cap_recv.c): the stack
  collects an SDU into a buffer from `alloc_buf` and calls `recv` with the
  complete SDU. It gives credits one SDU at a time: one for its first segment,
  the rest once that is in, and the next one when `recv` returns. Each SDU
  costs a credit round trip, so the SDUs are large (64 segments).
- **`seg_recv`**, [src/l2cap_seg_recv.c](src/l2cap_seg_recv.c)
  (`CONFIG_BT_L2CAP_SEG_RECV`, experimental in Zephyr 4.4): the stack hands
  over every segment as it arrives, and the application gives the credits
  itself. It gives 16 in advance and one back per segment, so the peer never
  waits for a credit.

Sending, in [src/l2cap_send.c](src/l2cap_send.c), is the same for both.

## How the data flows on the device

The data is kept in a 128 KB buffer in RAM (`STREAM_BUF_SIZE` in
[src/stream.h](src/stream.h)).

- **Upload:** every receive path runs in a thread of the Bluetooth stack: the
  GATT write callback in the Bluetooth RX thread; `recv` and `seg_recv` in the
  system workqueue on Zephyr 4.4, and in the Bluetooth RX thread from 4.5 on.
  It hands the bytes to `stream_received()`, which copies them into the buffer
  and updates the CRC. That is quick and never waits, so no other thread is
  needed. `recv` returns 0, and the stack then frees the SDU buffer and gives
  the next credit.
- **Download:** a thread of the application sends from the buffer: the GATT
  sender thread or the L2CAP sender thread. Sending blocks while all
  Bluetooth TX buffers are in use: `bt_gatt_notify()` called from a normal
  thread, or the L2CAP SDU buffer pool. So the loop runs at the speed of the
  link. An indication also waits for its confirmation. Blocking like that is
  not allowed in the RX thread or the system workqueue.

### Why RAM and not flash

Writing flash during a connection costs radio time. On the nRF54L15 each
ReRAM write reserves a radio-free slot of about 10 ms
(`CONFIG_SOC_FLASH_NRF_RADIO_SYNC_TICKER`) and aborts the connection event in
progress. Written in 1 KB steps, 256 KB took about 7 s: a sniffer showed
connection events cut short and every other one missed, and uploads stayed at
about 36 KB/s for GATT and L2CAP alike. Kept in RAM, the transfer runs at the
speed of the link.

## Throughput settings

See [prj.conf](prj.conf) and [src/main.c](src/main.c):

- 251-byte link-layer packets (Data Length Extension) and a 247-byte ATT MTU,
  so one radio packet carries one whole notification or L2CAP segment;
- the device asks for the 2M PHY on connect, then for the maximum data
  length. Not every central does it: a Zephyr controller under BlueZ stayed on
  1M, and an Intel AX211 left the device's TX side at 27 bytes. The controller
  refuses to start both procedures at once, hence one after the other;
- 8 ACL TX buffers, so more packets go out in each connection event;
- the peripheral asks for a 7.5–15 ms connection interval 100 ms after connecting;
- the console logs the interval, PHY and data length of every connection, and
  the size, time and speed of every transfer.

L2CAP:

- **Full packets.** The receive MPS is 247 bytes (one 251-byte radio packet).
  The first segment of an SDU also carries its 2-byte length, so a receive MTU
  of n × 247 − 2 fills n segments exactly. That is 15806 bytes (64 segments)
  for `recv` and 1974 (8 segments) for `seg_recv`. Sent SDUs are rounded down
  the same way to the peer's MPS.
- **One SDU buffer** for `recv`: the peer gets the credit for the next SDU
  only after `recv` returned, and by then the buffer is free again.

## Results

nRF54L15 DK as peripheral; Linux PC with an Intel AX211, BlueZ 5.85, bleak 3.1,
as central. 128 KB of data, 2M PHY, 251-byte packets, 247-byte ATT MTU,
15 ms connection interval, three runs each:

| Way | Upload (PC → device) | Download (device → PC) |
|-----|----------------------|------------------------|
| GATT | 131–142 KB/s | 142–152 KB/s |
| GATT acknowledged | 7.8–7.9 KB/s | 7.9 KB/s |
| L2CAP, `recv` (64-segment SDUs) | 90 KB/s | 154–160 KB/s |
| L2CAP, `seg_recv` (credits in advance) | 127–135 KB/s | 151–160 KB/s |

- Write commands and notifications are as fast as the link, but nothing
  confirms delivery or slows the sender. Acknowledged, GATT waits a round trip
  per chunk: the chunk goes out in one connection event and its answer comes
  in the next, so 242 bytes every 30 ms.
- L2CAP gives flow control and delivery at the speed of the link, as long as
  the receiver hands out credits ahead of the data. With `recv` the stack gives
  them one SDU at a time, and uploads lose a third; with `seg_recv` the
  application gives them in advance. Downloads are the same for both: the PC
  is the receiver there.
- A Bluetooth audio headset connected to the PC at the same time halved the
  speed of most transfers: disconnect it for the demo.
- On Linux, BlueZ does not update the characteristic MTU property on reconnect
  (it stays 20). [scripts/stream.py](../../scripts/stream.py) asks BlueZ for
  the MTU with AcquireWrite instead; with 17-byte chunks, uploads dropped to
  9 KB/s.

## Build

From the west topdir:

```shell
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_peripheral_stream -p auto
west flash
```

[prj.conf](prj.conf) enables `CONFIG_BT_L2CAP_DYNAMIC_CHANNEL` and
`CONFIG_BT_L2CAP_SEG_RECV`. It also enables `CONFIG_BT_SMP`: dynamic L2CAP
channels depend on it in Zephyr, even though nothing is paired here. SMP pulls
in the `mbedtls` and `tf-psa-crypto` modules (see [west.yml](../../west.yml)).

The sample has no board-specific files. It needs about 190 KB of RAM; on a
board with less, lower `STREAM_BUF_SIZE`.

## Test

On a Linux PC with Bluetooth, from the west topdir:

```shell
pip install -r zephyr-meetup-ble/scripts/requirements.txt

python zephyr-meetup-ble/scripts/stream.py gatt        # or gatt-ack, l2cap, l2cap-seg
```

The script finds the device by name ("BLE Stream") and uploads 128 KB of
random data (`--size` to change). It checks the upload against the CRC
characteristic, downloads the data again and compares it. It shows the
progress of both directions, then the time and KB/s of each. The L2CAP ways
use Linux kernel L2CAP sockets over the link that bleak holds, and need
Python 3.14 or newer. The device console logs each transfer with its
duration, speed and CRC32.
