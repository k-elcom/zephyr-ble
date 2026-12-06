# BLE peripheral: blocking in `disconnected()`

A trap for the move from Zephyr 4.4 to 4.5. The same code works on 4.4 and
misbehaves on 4.5.

**Bad practice, on purpose.** `disconnected()` waits for the Bluetooth stack,
which no Bluetooth callback should do, on any Zephyr version. Zephyr 4.4
happened to let this one pass; 4.5 does not. Code like this is what the 4.5
change breaks, and, as far as we found, the only thing it breaks (see
[Code that does not wait is not affected](#code-that-does-not-wait-is-not-affected)).

After a disconnection, the device advertises fast for 10 s so the peer can
come back quickly, then slowly, to save power. `disconnected()` **waits** for
the reconnection itself: `connected()` gives a semaphore. See
[src/main.c](src/main.c).

## What changed in Zephyr 4.5

Zephyr 4.5 runs more of the host's work, and so more application callbacks,
in the Bluetooth RX thread (`BT RX WQ`) instead of the system workqueue
(`sysworkq`), see the 4.5 migration guide and
[zephyr#93033](https://github.com/zephyrproject-rtos/zephyr/pull/93033):

| Callback | Zephyr 4.4 | Zephyr 4.5 |
|----------|------------|------------|
| `bt_conn_cb.disconnected()`, `recycled()` | `sysworkq` | `BT RX WQ` |
| L2CAP channel `recv()` / `seg_recv()` | `sysworkq` | `BT RX WQ` |
| `connected()` and other HCI events, GATT callbacks | `BT RX WQ` | `BT RX WQ` |

A new connection is reported to `connected()` from the RX thread:

- **Zephyr 4.4:** `disconnected()` waits in the system workqueue, the RX
  thread reports the new connection, and the wait ends at once. It works.
- **Zephyr 4.5:** `disconnected()` waits in the RX thread itself. The new
  connection sits in the RX queue behind `disconnected()`, so the wait always
  runs out. The device decides that nobody came back, and only then learns
  about the peer, which has been connected for 10 s. Meanwhile the host
  answers nothing: the peer waits 10 s for its first GATT response.

`CONFIG_BT_MAX_CONN=2` leaves room for the new connection: the stack frees
the old connection object only after `disconnected()` returns. The log names
the thread of each callback (`CONFIG_THREAD_NAME`).

The fix is the same on both versions: no waiting in a Bluetooth callback.
Start a timer (a `k_work_delayable`) in `disconnected()`, and cancel it in
`connected()`.

## Code that does not wait is not affected

A callback that calls the Bluetooth API without waiting for the result
behaves the same on 4.4 and 4.5, wherever it runs. With two peers connected,
for example, `disconnected()` may notify the remaining peer that one left,
or start a GATT read of its name and log the name in the read callback. The
ATT layer never blocks in the system workqueue or in the RX thread, on either
version: `bt_att_chan_create_pdu()` and `bt_att_req_alloc()` take their
buffers with `K_NO_WAIT` there, and 4.5 also turns `K_FOREVER` into
`K_NO_WAIT` on the Bluetooth workqueue. So moving `disconnected()` from one
thread to the other changes nothing for such code.

What 4.5 breaks is waiting in a callback. On 4.4, the only waits that worked
were those for an HCI event, such as the new connection here, with no data
arriving meanwhile. Waiting for a GATT answer (the read result, or an
indication's confirmation) hangs on 4.4 too. On every received data packet,
the RX thread first flushes TX notifications in the system workqueue
(`bt_conn_recv()` → `bt_conn_tx_notify(conn, true)`), and the system
workqueue is the one waiting.

One more thing to check after the move: `disconnected()` now runs on the RX
thread's stack (`CONFIG_BT_RX_STACK_SIZE`), not on the system workqueue's
stack.

## Build

From the west topdir of a Zephyr 4.4 workspace (this repository's
[west.yml](../../west.yml)) or a Zephyr 4.5 one
([west-4.5.yml](../../west-4.5.yml)), the same command:

```shell
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_peripheral_blocking_disconnected -p auto
west flash
```

## Test

Run [scripts/blocking.py](../../scripts/blocking.py) (Linux), and watch the
console of the DK. It connects, disconnects, connects again and measures how
long that takes:

```shell
python zephyr-meetup-ble/scripts/blocking.py reconnect
```

Zephyr 4.4:

```
Connected; disconnecting
Connected again, the device answered after 0.6 s
OK
```
```
<inf> main: Connected, in BT RX WQ
<inf> main: Disconnected (reason 0x13), in sysworkq
<inf> adv: Advertising fast as "BLE Blocking Disconnected"
<inf> main: Connected, in BT RX WQ
<inf> main: The peer is back
```

Zephyr 4.5:

```
Connected; disconnecting
Connected again, the device answered after 10.4 s
OK
```
```
<inf> main: Connected, in BT RX WQ
<inf> main: Disconnected (reason 0x13), in BT RX WQ
<inf> adv: Advertising fast as "BLE Blocking Disconnected"
<wrn> main: Nobody came back within 10 s
<err> adv: Advertising failed to start (err -12)
<inf> main: Connected, in BT RX WQ
```

The failed advertising follows from the same mistake: the device believes it
is alone, but both connection objects are in use.

When the script ends it disconnects, and on both versions the device then
reports, correctly, that nobody came back.
