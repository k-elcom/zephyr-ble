# BLE peripheral: blocking in L2CAP `recv()`

A trap for the move from Zephyr 4.4 to 4.5. The same code works on 4.4 and
hangs the Bluetooth host on 4.5.

**Bad practice, on purpose.** `recv()` waits for the Bluetooth stack, which no
Bluetooth callback should do, on any Zephyr version. Zephyr 4.4 happened to
let this one pass; 4.5 does not. Code like this is what the 4.5 change
breaks, and, as far as we found, the only thing it breaks (see
[Code that does not wait is not affected](#code-that-does-not-wait-is-not-affected)).

The device accepts an L2CAP channel (PSM `0x0080`). Each message on it asks
the device to switch the link to the other PHY (1M ↔ 2M). `recv()` starts the
switch, **waits** for the `le_phy_updated()` callback, and replies with the
new PHY: `PHY 1M` or `PHY 2M`. See [src/recv_phy.c](src/recv_phy.c).

## What changed in Zephyr 4.5

Zephyr 4.5 runs more of the host's work, and so more application callbacks,
in the Bluetooth RX thread (`BT RX WQ`) instead of the system workqueue
(`sysworkq`), see the 4.5 migration guide and
[zephyr#93033](https://github.com/zephyrproject-rtos/zephyr/pull/93033):

| Callback | Zephyr 4.4 | Zephyr 4.5 |
|----------|------------|------------|
| L2CAP channel `recv()` / `seg_recv()` | `sysworkq` | `BT RX WQ` |
| `bt_conn_cb.disconnected()`, `recycled()` | `sysworkq` | `BT RX WQ` |
| `connected()`, `le_phy_updated()` and other HCI events, GATT callbacks | `BT RX WQ` | `BT RX WQ` |

The PHY switch is reported by an HCI event, which the host processes in the
RX thread:

- **Zephyr 4.4:** `recv()` waits in the system workqueue, the RX thread
  reports the switch, `recv()` replies. It works.
- **Zephyr 4.5:** `recv()` waits in the RX thread itself. The event sits in
  the RX queue behind `recv()`, which waits for the event: a deadlock. No
  reply comes, and the host does nothing any more until a reset.

The log names the thread of each callback (`CONFIG_THREAD_NAME`).

## Why not wait for a GATT answer

Waiting for an indication confirmation or a GATT read response in `recv()`
looks like the obvious example, but it hangs on Zephyr 4.4 too, for another
reason: on every received ACL packet the RX thread first flushes the
connection's TX notifications, which run in the system workqueue
(`bt_conn_recv()` → `bt_conn_tx_notify(conn, true)`). With `recv()` blocking
the system workqueue, the RX thread blocks as soon as any data comes in.
(With `CONFIG_BT_CONN_TX_NOTIFY_WQ=y` the TX notifications get their own
workqueue, and such waits work on 4.4, but still hang on 4.5.)

The PHY update is an HCI event, not data, so on 4.4 it gets through, as
long as the peer sends no data during the wait. That is why the host
script lets BlueZ finish its GATT traffic for 3 s before it opens the
channel.

The fix is the same on both versions: no waiting in a Bluetooth callback.
Return `-EINPROGRESS` from `recv()` and do the slow part in a thread of your
own, then call `bt_l2cap_chan_recv_complete()`.

## Code that does not wait is not affected

A callback that calls the Bluetooth API without waiting for the result
behaves the same on 4.4 and 4.5, wherever it runs. Examples: sending a
notification, or starting a GATT read and using the result in its callback.
The ATT layer never blocks in the system workqueue or in the RX thread, on
either version: `bt_att_chan_create_pdu()` and `bt_att_req_alloc()` take
their buffers with `K_NO_WAIT` there, and 4.5 also turns `K_FOREVER` into
`K_NO_WAIT` on the Bluetooth workqueue. So moving a callback from one thread
to the other changes nothing for such code.

What 4.5 breaks is waiting in a callback. On 4.4, the only waits that worked
were those for an HCI event with no data arriving meanwhile, as here.

One more thing to check after the move: the callback now runs on the RX
thread's stack (`CONFIG_BT_RX_STACK_SIZE`), not on the system workqueue's
stack.

## Build

From the west topdir of a Zephyr 4.4 workspace (this repository's
[west.yml](../../west.yml)) or a Zephyr 4.5 one
([west-4.5.yml](../../west-4.5.yml)), the same command:

```shell
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/ble_peripheral_blocking_recv -p auto
west flash
```

## Test

Run [scripts/blocking.py](../../scripts/blocking.py) (Linux, Python 3.14 or
newer), and watch the console of the DK:

```shell
python zephyr-meetup-ble/scripts/blocking.py phy
```

Zephyr 4.4, all three messages answered:

```
Sent 'switch', reply 'PHY 1M'
Sent 'switch', reply 'PHY 2M'
Sent 'switch', reply 'PHY 1M'
OK
```
```
<inf> main: Connected, in BT RX WQ
<inf> recv_phy: PHY updated to 2M, in BT RX WQ
<inf> recv_phy: recv() 6 B, in sysworkq
<inf> recv_phy: Waiting for the switch to 1M
<inf> recv_phy: PHY updated to 1M, in BT RX WQ
<inf> recv_phy: PHY switched
...
```

Zephyr 4.5, stuck at the first message:

```
Error: no answer within 5 s: the device's Bluetooth host is stuck
```
```
<inf> main: Connected, in BT RX WQ
<inf> recv_phy: PHY updated to 2M, in BT RX WQ
<inf> recv_phy: recv() 6 B, in BT RX WQ
<inf> recv_phy: Waiting for the switch to 1M
```

Reset the DK after a hang (`nrfutil device reset` or the reset button).
