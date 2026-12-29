# 01 — FunctionDB transport: how a message gets into DIMManager

This is the mechanism AA+ uses to inject. It is a **local, synchronous RPC** between
processes on the IHU main SoC — not a network protocol, not pub/sub. Everything here was
RE'd from `UICommonLib.dll`, `NStandardLib.dll`, `NEventBaseLib`, and `DIMManager.exe`
(see the master note for exact VAs).

## FunctionDB in one paragraph

A server process calls `RegisterServer(name)` and gets a numeric **EB id** plus a slot in
a shared registry. `DIMManager.exe` registers as **"DIMMANAGER"**, EB id **0x000E**.
Clients resolve the server by name and talk to it through a **named shared-memory queue**
and a set of **named kernel objects**. A message's type is its **`funcID`**:

```
funcID = (serverEBid << 16) | localFunctionIndex
```

So the turn-by-turn arrow call is `funcID = 0x000E0004` = DIMManager (0x000E) · function
4 (`TbTArea`). The guide/picture call is `0x000E000D` (`DimTbTCreatePicture`).

The normal client API is `new UI_FunctionDBClient(...names...)` → `Initialize()` →
`ConnectToServer(0x000E,0)` → `PushFuncID(...)` → `PushArg(...)` × N → `ExecFunctionCall()`.
**AA+ does not use that API** — see "Why we use manual transport" below.

## The queue: slot 14 (`0x0E`)

Per-server queues are named `UI_FUNCDB_QUEUE_FUNCTION_%02d`; DIMManager's is slot **14**
(decimal) = `UI_FUNCDB_QUEUE_FUNCTION_14`. It is an ordinary named file-mapping you can
open with `CreateFileMappingW` / `OpenFileMapping` when it already exists.

**Layout, from the mapped base** (corrected after the v0.1 sniffer snapshot was found to
be shifted 4 bytes by an NMemory size prefix):

| Offset | Field |
|---|---|
| `+0x00` | NMemory size prefix (`0x10410`) |
| `+0x04` | capacity (`0x10400`) |
| `+0x08` | `writeOff` |
| `+0x0C` | `readOff` |
| `+0x10` | `syncWord` |
| `+0x14` | `DATA` — and **`DATA[0] = funcID`** (exactly what `PushFuncID` writes) |

Arguments follow `funcID` **by value**, little-endian, 4-byte aligned, with **no
per-element type tags and no array-count words** (the receiver pre-sizes its arrays, so
counts are implicit). Each pushed object is preceded by one non-zero **presence-marker**
word (the original `PushArg((int)obj)` pointer); cross-process that address is meaningless,
so the receiver treats it only as present/absent and `Unpack`s the bytes after it. **This
is why we can craft or byte-replay a whole message image** — no live pointers are needed.

Primitive encodings: `int`/`bool`/`enum` → 4 bytes; `NString` → `[u32 charCount][UTF-16LE,
no NUL][pad to 4 bytes]`; `JintArray` → `len × i32`; `JStringArray` → `len × NString`.

## The named objects

| Object | Name | Kind | Role |
|---|---|---|---|
| Queue | `UI_FUNCDB_QUEUE_FUNCTION_14` | shared mem | carries the message |
| Mutex | `UI_FUNCDB_QUEUE_SYNC_FUNCTION_14` | Win32 mutex | serializes writers |
| Per-slot flip event | `UI_FUNCDB_SERVER_FUNCWAIT_14` | auto-reset event | the server's intra-call rendezvous (it **blocks** on this after dispatch) |
| **Process wake event** | **`EVHANDLER_EVNAME_DIMMANAGER.EXE`** | auto-reset event | what actually wakes DIMManager's event loop so it runs its dispatcher |

The single most important runtime fact: **the server is woken by its *process* event, not
by the per-slot flip event.** DIMManager registers itself as an `NEventHandler` interrupter;
its event loop waits on `EVHANDLER_EVNAME_<procname>`, built as
`CreateEventW(auto)` over `GetCurrentProcessName()` uppercased with `.EXE` kept →
**`EVHANDLER_EVNAME_DIMMANAGER.EXE`** (confirmed on-car as the only candidate that exists).
The v0.1 injector fired only `FUNCWAIT_14` and the server never woke; firing the EVHANDLER
event fixed it.

## The handshake (`syncWord` 1 → 2 → 4 → 0)

The server's dispatcher (`UI_FunctionDBServer::DoAction`) loops:

```
while (syncWord != 0) {
    Lock(mutex);
    old = InterlockedExchange(syncWord, 2);
    if (old == 1) {                      // a client has posted a call
        funcID = DATA[readOff];
        dispatch funcTable[funcID & 0xffff];   // index 4 = TbTArea
        syncWord = 4;                    // "done, parked"
        NotifyEventToClient();           // fires CLIENT_FUNCWAIT_NAME
        Unlock(mutex);
        Wait(SERVER_FUNCWAIT_14, INFINITE);   // <-- blocks until released
    } else {
        syncWord = 0; LPCError1; Unlock(mutex);
    }
}
```

So after it processes our message the server sets `syncWord = 4` and **blocks INFINITE on
`SERVER_FUNCWAIT_14`**, waiting for the client to release it. If nobody releases it,
**DIMManager's main thread hangs and the cluster/HUD freeze until reboot** — the one real
hazard of injecting this way.

## The safe write path (what the injector does)

Manual transport, self-healing, used by every injector tile (`do_inject`):

1. `WaitForSingleObject(mutex)`.
2. Require `syncWord == 0` (idle); if not, back off (a real DimManager call is in flight).
3. Write `DATA[0..n]` = the message words; set `writeOff = n*4`, `readOff = 0`.
4. Set `syncWord = 1` **last**.
5. `SetEvent(EVHANDLER_EVNAME_DIMMANAGER.EXE)` to wake the server.
6. Release the mutex and poll `syncWord`:
   - reaches **4** → the server dispatched and is parked on its Wait: take the mutex, set
     `syncWord = 0`, release, then `SetEvent(SERVER_FUNCWAIT_14)` to let the server's loop
     read `0` and exit cleanly (no `LPCError`). **Outcome 1 = success.**
   - stuck at **1** past ~1 s → the wake didn't land (wrong EVHANDLER name): restore
     `syncWord = 0`, report NOCONSUME, change nothing.

**Self-heal rule:** if `syncWord` never clears, the injector must restore it to `0` itself,
or HMIManager's next real `ExecFunctionCall` sees a non-zero `syncWord` → `LPCError` → its
genuine TbT call fails and the real arrow stops refreshing.

## Why we use manual transport, not the client API

The full `UI_FunctionDBClient` works, but its **reply/notify events are fixed global names
with no PID** (`UI_FUNCDB_CLIENT_FUNCWAIT_NAME` / `..._EVENTWAIT_NAME`). FunctionDB assumes
**one** client process (HMIManager). A second full client would share HMIManager's reply
event and could misroute DimManager's ack, disturbing the HMI. Also `ConnectToServer`'s
`CheckAndRegisterServerPanels` may dereference a real UI object for EB id 0x0E, which would
crash a fake-UI standalone. The **per-server queue + `_SYNC_` mutex are multi-client-safe**;
only the client reply objects are singletons. So we attach the queue, hold the mutex, write
the bytes, and fire the wake event ourselves — avoiding both the collision and the panel
dependency.

## Takeaways

- One injected `funcID 0x000E0004` into queue 14 reaches the live renderer and drives both
  the DIM and the HUD.
- Correctness hinges on firing **`EVHANDLER_EVNAME_DIMMANAGER.EXE`** and on **releasing
  `SERVER_FUNCWAIT_14`** after the server parks; skip the release and DimManager hangs.
- Arguments are by value, so messages can be **byte-replayed** from a capture — which is
  exactly how the real factory arrow frame was reproduced (see
  [`03-message-formats.md`](03-message-formats.md) and
  [`04-per-surface-split.md`](04-per-surface-split.md)).
