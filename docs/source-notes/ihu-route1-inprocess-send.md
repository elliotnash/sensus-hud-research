# ihu-route1-inprocess-send

*Route 1 — the fast HUD path: run code INSIDE DIMManager.exe and call DimService's chart send primitive directly, bypassing the ~1s FunctionDB queue-14 handshake. Full in-process send contract + DLL-plant injection plan, RE'd 2026-12-27.*

Goal: a NEW, fast path to push HUD content, replacing the current glyph+text path whose
FunctionDB queue-14 handshake costs ~1 s/write (manual race-avoidance waits). See
[ihu-hud-tbt-path](ihu-hud-tbt-path.md) (the current path), [ihu-hud-framebuffer](ihu-hud-framebuffer.md) (the DU/plane route, dead for HUD),
ihu-probe-tile-runtime (why a 2nd :50000 peer can't draw). All addresses are in
`DIMManager.exe` (Ghidra `/DIMManager.exe-2bac87`, imagebase 0x10000, ARM Thumb-2), renamed +
plated + saved in the shared pyghidra project.

## The corrected transport model (settles the earlier ambiguity)

`DIMManager.exe` (process `DimService`) is a TCP **CLIENT** that connects OUT to the cluster/display
ECU at **198.18.24.1:50000** and **SENDS rendered charts** `0xA01`–`0xA08`. Chart **`0xA06` =
TbTArea** carries the turn arrow (inline glyph pixels + text) that the cluster paints on the DIM
12.3" AND the windshield HUD. The cluster ECU is the server; its firmware is not in our dump.

This corrects the older [ihu-hud-tbt-path](ihu-hud-tbt-path.md) "CRUCIAL STRATEGY CORRECTION" ("TBT flows
server→DimService; sending to :50000 can't draw"). That was the *probe's* inference from connecting a
2nd PEER client to the cluster server — a 2nd peer only disrupts DIMManager's real session (blanked
the HUD arrow on connect; see ihu-probe-tile-runtime). The actual arrow-drawing IS DIMManager
sending charts out over its own established, validated session. **Route 1 reuses exactly that
session** — which is why it genuinely draws, and why it is the right fast path.

## What "route 1" means and why literal route 1 is blocked

Route 1 (user's pick): inject pre-built chart bytes directly into DIMManager's send/encode queue,
bypassing the FunctionDB handshake. **Literal cross-process route 1 is BLOCKED:** the encode queue
(`inst+0x78`/`+0x7c`) is a **private in-process heap `NQueue` of `NMemory`** (`operator_new` +
`NQueue::Push` under an `NSyncObject`; push=`FUN_000364a4`, pop=`FUN_00036850`) — NOT a named
shared-memory object, so AA+ (a separate process) cannot write it the way it writes FunctionDB
queue 14. The `:50000` socket is likewise private to DIMManager, and a 2nd peer can't draw.

⇒ **Route 1 reduces to: execute code INSIDE `DIMManager.exe`, then call the send primitive directly.**
Once in-process it fully bypasses the queue-14 `syncWord` handshake and the `SERVER_FUNCWAIT`
INFINITE block that cost the ~1 s, and it reuses DIMManager's live cluster session.

## In-process send contract (everything a shim needs)

**Instance:** the DimService singleton is a global pointer at **`DAT_00165724`** (`.data`).
`DimSvc_GetInstance` @0x2909c is literally `return *(void**)0x165724`. Constructed by
`UIDimService_DataManagement_ctor` @0x2da8c (which also stores the global). TbTThread singleton =
`DAT_00165b6c`.

**Object layout** (offsets into the instance; from the ctor, plated in Ghidra):

| off | what |
|-----|------|
| +0x30 | owner/parent |
| +0x34 | `UIDimStateManager*` — connect state |
| +0x3c | FILE/image ctx (0x7e4; `CreateImageData` fopen's here) |
| +0x54 | scratch buffer (image path / decoded bytes) |
| +0x58 | **CHART BUILD BUFFER** (0x64000 = 400 KB; builders write header+body here) |
| +0x5c | build size/cursor |
| +0x64 | `NSyncObject` #1 |
| +0x68 | logger |
| +0x74 | `NSyncObject` #2 |
| +0x78 | **encode NQueue A** (`SetQueData` push target; NSyncObject-locked) |
| +0x7c | encode NQueue B / staging |
| +0x80 | response StaticQueue sender (0x64008-byte slots; `FUN_000373d4` push) |
| +0x84 | response NQueue (cap 10) |
| +0x8c | `UIDimService_TbTThread*` (glyph renderer → TbTPicMng) |
| +0x90 | TbTPicMng (0xd38; `GetReadTblNo`/`GetReadTblPicData`) |
| +0x94 | TbTPicRing (0x1e = 30 entries) |
| +0xb0/+0xb1/+0xb2 | notification/activation state (builders set before send) |
| +0x2c4 = 0, +0x2c8 = 1 | `SetQueData` param5/param6 |

**Connect guard** (`showDim_SendData` bails gracefully if dead, so the shim need not manage the
socket): `UIDimStateManager::Get_ConnectState` @0x23754 on `*(inst+0x34)` returns
`*(mgr+0xb8)==2 && *(mgr+0xf4)==1`. In normal operation (nav/DIM running) this is true and DIMManager
keeps it alive.

**Header seq:** `DimSvc_GetHeaderSeqNo` @0x2a03c returns a per-chart constant — for **`0xA06` it is
`0x5A`** (matches the capture `BA 06 01 5A`). (0xA05→0x50, 0xA01→0x46/0x32/0x3c by appId, etc.)

**Chart framing** (16-byte big-endian header from `DimSvc_SetHeaderDataNoEnc`, then body):
`00 BA | <chartID BE16> | <bodylen BE32> | BA | <chartID&0xFF> | 01 | <seq> | 02 01 01 00`, with
`bodylen` (= total−8) patched at offset 4 after the body is built. TbTArea body =
`PutBufValBE(actId) PutBufValBE(deactId) PutBufValBE(N)` then per-item records + inline image bytes
(4-byte BE length prefix). Caps: chart buffer < 0x64000, per-image raw < 0x32000 (200 KB), source
file < 0x25800 (~150 KB).

**The send primitive** (two equivalent in-process calls):
- Build into `inst+0x58`, then `DimSvc_showDim_SendData(inst, size, 0xA06)` @0x3024c — the canonical
  path (guard → TCPSendData → SetQueData → encode queue → send). For a custom frame the easiest is to
  call the builder `DimMgr_TbTArea_showDimUpdateNoEnc` @0x34ee4, or replicate its bytes directly into
  `+0x58` (avoids constructing EB `JintArray`/`JStringArray` item objects).
- Senders by chart: FullApp 0xA01 `DimMgr_FullAppScreen_showDimUpdateNoEnc` @0x33db8 (2× inline
  SetStringImage 200 KB, ack-gated via `MoveQueData_AckGated` @0x29428); ItemUpdate 0xA02 @0x342b8;
  Notification 0xA04 @0x346a4; SoundArea 0xA05 @0x34c58; TbTArea **0xA06** @0x34ee4; Hitlist 0xA08
  @0x35384/@0x35a48. Packers: TbTArea `DimMgr_TbTArea_PackItemsNoEnc` @0x32d28, SoundArea @0x32900,
  FullApp @0x31b28.

**Fast image source (pair with route 1):** `SetStringSharedMemory` /
`UIDimService_SharedMemoryData PassKey=%s` — DIMManager can open a **named shared-memory region by a
string "PassKey"** and read image bytes from it instead of `fopen`-ing a file (which hits disk and is
capped ~150 KB). This removes the per-frame disk + decode cost. (Its exact item-type dispatch is NOT
yet pinned — it is in the ItemUpdate/Hitlist packer, not TbTArea; confirmed present via its strings.)
The ordinary image item `SetStringImage` type=2 @0x30884 and the keyed glyph `SetStringTbTImage`
@0x2f9f8 both memcpy RAW decoded pixels inline into the chart.

## Threading — the design-critical constraint

The TbTArea builder is invoked from the **FunctionDB dispatch handler** for funcID `0x000E0004`
(`@0x17xxx` → `DimMgr_TbTArea_SendUpdate_wrap` @0x15e1c), i.e. on the **FunctionDB server thread**
(the thread woken by `SERVER_FUNCWAIT_14` / `EVHANDLER_EVNAME_DIMMANAGER.EXE`). The whole pipeline
is designed for that one thread:
- Build buffer `+0x58` is used with no lock.
- `SetQueData` @0x2e278 reorders BOTH encode queues (`+0x78`↔`+0x7c`) for opeId dedup and uses the
  shared scratch `+0x5c` (memset + pop target) with no top-level lock.
- The socket write is **event-driven, not synchronous in `SetQueData`**: on queue-full (and normally
  after enqueue) `FUN_00021e10(*(inst+0x4c), …)` posts an NEvent (`0x2102`) and the loop drains the
  queue → socket. There is a dedicated `UIDimService_TbTThread` (+0x8c, glyph renderer) and a
  `ResponseControl` ack/retry layer (`DimSvc_ResponseNackRetry` @0x1ffec, `MoveQueData_AckGated`
  @0x29428).

**⇒ A foreign shim thread must NOT call `showDim_SendData` OR `SetQueData` directly** — it races the
`+0x58` build buffer, the `+0x5c` scratch, and the queue reorder. The send **must be marshaled onto
DIMManager's loop thread**. Clean options: (A) post an **NEvent to DIMManager's own event queue** and
handle it on the loop (in-process, cheap — this is what the FunctionDB wake does, minus the slow
client-side `syncWord` handshake); or (B) register the shim as a **second `NEventHandler`** on the
loop (NEventBaseLib). AA+ signals via a named event + shared-mem frame; the shim's handler runs on
the loop and builds+sends. Either way the send interleaves with DIMManager's own builds, never
concurrent. The ~1 s cost of the current path is the FunctionDB *client-side* handshake (shared
queue 14 with HMIManager + race-avoidance waits), which an in-process NEvent post avoids entirely.

## Injection mechanism — DLL plant

DIMManager imports 12 DLLs: `AppSettingLib`, `COREDLL`, `EBLib`, `FontLib`, `GraphicsLib`, `IPILib`,
`NDeviceLib`, `NEventBaseLib`, `NStandardLib`, `NStorageLib`, `UICommonLib`, `WS2`. The practical
WinCE 7 mechanism (we can already write the APL dir + reboot via VBF, like the tiles):

1. **Plant** a shim DLL that DIMManager loads at boot — proxy/replace one of the custom APL-dir DLLs
   (candidates: `IPILib`, `UICommonLib`, `AppSettingLib`, `EBLib`), forwarding all real exports, or
   add it as an import. `DllMain(PROCESS_ATTACH)` runs inside DIMManager.
2. On attach, the shim: resolves the instance (`*(void**)0x165724`); registers as a 2nd NEventHandler
   interrupter on DIMManager's loop; creates a named shared-memory command ring + event that AA+
   writes to.
3. Per frame, AA+ writes a pre-built chart (or just the image bytes + itemID / a PassKey to a
   shared-mem image) into the ring and signals the event. The shim's handler runs ON the loop thread:
   ensures connected, builds `0xA06` into `+0x58`, calls `showDim_SendData(inst, size, 0xA06)`.

Net path: `AA+ → (named shared mem + event) → in-proc shim → showDim_SendData → :50000 → cluster`.
No FunctionDB handshake; no disk (with the PassKey image source); no per-write 1 s wait.

## Achievable throughput (expected)

Bounded by the cluster's chart-accept rate over the internal link, not by any local handshake. Small
TbTArea charts (glyph-region, not a full framebuffer) should push at ~10–30 fps; large/FullApp images
are ack-gated (slower). This is chart-over-TCP into a small itemID-positioned region — NOT scan-out
video. To be measured on-car once the shim exists.

## The remaining ON-CAR unknown (unchanged by route 1)

Route 1 makes *sending* fast; it does NOT by itself prove the HUD will paint **arbitrary pixels**.
The only HUD-reaching chart is TbTArea `0xA06`, and the on-car v0.3 probe showed an image did NOT
render at itemID 2 (a text slot) — a HUD-specific image itemID is untested. First on-car step: sweep
TbTArea itemIDs with an inline `SetStringImage` and watch the HUD.

**This test is built and ready to run (no shim needed):** `tile-bench/ihu-tbt-imgsweep-tile/` (VBF
`build/vbf/IHUHUDIm_v0.1.0.vbf`, PackageID `0x000000D9`). It uses the existing (slow) FunctionDB
injector transport to send a TbTArea where one item is converted to an image item (`type 2`,
`SetStringImage`) whose name points at a bundled test image (`hudtest.bmp`, shipped to the tile's own
flash app dir so DIMManager can `fopen` it). It cycles that image across all ten itemIDs (var 0 =
stock-arrow baseline; vars 1..10 = image at itemID 1..10; then CLEAR). Photograph BOTH the DIM and the
HUD per tap. If the image lands on the HUD at some itemID → route 1 can push arbitrary pixels there;
if only on the DIM (or nowhere) → the HUD takes glyphs/text only and the arbitrary-image plan changes.
Offline wire-format verified (`test/verify_imgsweep.py`: the baseline reproduces the captured
`ARROW_PAIR` byte-for-byte). This de-risk should run BEFORE investing in the DLL-plant shim build.

## Open sub-questions / next RE

- Pin `SetStringSharedMemory` dispatch (item type) + the PassKey `OpenFileMapping`/size logic — the
  disk-free image source. (Strings: "DIM ## SetStringSharedMemory : string %s",
  "UIDimService_SharedMemoryData PassKey=%s", "..._SH_MEM_PATH_SIZE_ERROR", "SH_MEM_OPEN_ER".)
- Confirm the exact NEventHandler/interrupter registration API DIMManager's loop uses (NEventBaseLib)
  so the shim can register cleanly — vs. the fallback of hooking an existing handler.
- Identify which APL DLL is cleanest to proxy (smallest export surface, loaded early) — needs the
  import tables of the candidate DLLs.
- Verify on-car that `showDim_SendData` from the shim draws without the queue-14 handshake, and the
  real rate.

## Ghidra annotations index (this work, saved 2026-12-27)

`DimSvc_GetInstance`@0x2909c (plate: full route-1 recipe), `UIDimService_DataManagement_ctor`@0x2da8c
(plate: object layout), `UIDimStateManager::Get_ConnectState`@0x23754, `DimSvc_GetHeaderSeqNo`@0x2a03c,
`DimSvc_showDim_SendData`@0x3024c, `DimSvc_SetQueData`@0x2e278, `DimSvc_TCPSendDataFullApp`@0x2e14c,
`DimSvc_MoveQueData_AckGated`@0x29428, `DimSvc_ResponseNackRetry`@0x1ffec,
`UIDimService_TbTThread_ctor`@0x3ad2c, builders/packers as listed above,
`DimMgr_TbTArea_SetStringImage`@0x30884, `DimMgr_TbTArea_SetStringTbTImage`@0x2f9f8.
