# 09 — Open questions & next steps

What's unresolved or deliberately parked, with the cheapest way to settle each.

## Tuning (small, shipping)

- **The three distance bands.** `hud_near_m(speed)` uses first-guess thresholds (~150 m under
  50 km/h, ~500 m under 90, ~1600 m highway, 450 m on no GPS fix). Tune from a real drive log —
  `hud.c` already prints distance + speed per maneuver and at each near/far crossing. Needs a
  drive, not a parked test.
- **Layout blink / fall-back to the plain view** — *resolved in hud8, pending a confirm drive.* The
  root cause was not the render gap but the phone dropping guidance state mid-route: AA nav `0x8003`
  **state 2** (neither guiding nor rerouting), which the sticky cluster plus an immediate deactivate
  turned into a blink. AA+ now waits a 3 s grace before teardown. A separate **~0.5 s drop to the
  plain layout at every turn** (tight city routes) is **not** a content/layout field — it's the display
  gate `0x2f0d8` **dropping** a *keyed* arrow whose `(routeSeqNo, crossNo)` slot hasn't rasterized yet
  (the v0.7/v0.8 cold-start race); while nothing is sent the HUD leaves nav, then the arrow pops back
  once rendered. Two theories were chased first and both disproven on-car: "no-glyph → plain" (the hud7
  neutral stayed nav) and "ambRoadNum=2 → plain" (v0.12/v0.14 frames were nav); hud10's delete-removal
  and hud11's rising-seqNo double-buffer were built on them and reverted. hud12 (= the hud7 model) added a
  `crossNo 0xFFFFFFFF` neutral, which the gate always sends, to mask each delete+re-guide, arming the keyed
  arrow only after `HUD_RENDER_MS` — but **it still flashes on a tight city route** (user drove it,
  2026-12-28): the HUD briefly leaves nav at a direction change and the old glyph flashes. **Not fixed —
  hud12 is only the current baseline.** The clean transition is being isolated on the bench
  (a standalone transition bench, the ancestor of this repo's [`../tile/`](../tile/README.md), six A→B
  strategies) before the answer goes back into hud.c. Still-open sub-causes: the keyed arrow armed before
  its slot rasterizes (gate drop), a stale glyph in the reused slot, and possible cluster-side re-layout on
  a glyph switch (that ECU isn't in Ghidra, so the bench is ground truth).

  **Bench drive result (2026-12-28, user drove `ihu-tbt-transition` v0.1):** H0 (a byte-/order-faithful
  replay of hud12's same-slot burst, incl. the straight-depart pre-seed) was **clean — never left nav**,
  on the same car. H3 (X-fade: hold the old rasterized arrow, render B on a fresh higher key, switch only
  after it rendered, delete the old slot last) and H5 (pre-render both, pure swap) were **both clean AND
  killed the ~1 s arrow-blank**. So the per-turn non-nav flash is **NOT the TbT sequence or its timing** —
  that is sound on an idle DimManager. The flash is **environmental**: the only difference from the app was
  a loaded vs idle DimManager. **Leading explanation** (fits every solid data point — H0/H3/H5 clean, hud12
  flashes, and the log's "flash at the burst, not the arm"): the same-slot burst tears the old arrow down
  (neutral mask + delete + re-key) and relies on the `0xFFFFFFFF` neutral being **promoted to the shown
  frame before the delete/re-key lands**; the display path (the neutral) and the picture path (delete+guide)
  are different DimManager subsystems with no ordering guarantee, so under the app's load there is a
  one-frame gap where the old arrow's slot is gone but the neutral hasn't landed → the cluster has no valid
  frame → it drops to non-nav. On the idle bench the neutral promotes instantly, so H0 never gapped. The
  **rule that fits all of it: the flash happens whenever the shown frame is torn down before a valid
  replacement is confirmed on screen.** **Fix (recommended): port H3** — it holds the old, already-rasterized
  arrow continuously and never deletes/retires the shown slot until the replacement is up, so it is
  structurally immune. (Note hud11 looked similar but failed for a different reason than a too-short wait:
  it switched the trailer onto a *fresh cold key* and deleted the old slot in the same breath, tearing the
  shown arrow down before the new key was confirmed up. The wait length is NOT the cause — H0, armed at the
  same `HUD_RENDER_MS`=1200 ms on a reused key, drove **clean** on-car; so "1200 ms too short" is unproven
  and in fact contradicted. What makes H3 immune is the *structure* — hold the old rasterized arrow across
  the whole window, switch only after, delete last — not a larger delay value. hud13 uses 3500 ms for extra
  margin, but that is belt-and-suspenders, not the fix.) The AA+ fork has shipped the port (hud13); the
  next drive adds per-inject logging to confirm the mechanism. Treat the older hud10/hud11 notes as
  unreliable (internally inconsistent; superseded by this drive).

## Parked (needs on-car work)

- **The glyph map** — which lever selects which arrow pictograph, for the forward-turn / fork /
  ramp catalogue. (The **roundabout exit** case is already solved — `routeDir` under
  `symbolType 0x10`, shipped in hud8; see [`05-glyph-map.md`](05-glyph-map.md).) The working lever
  is **`routeDir`** under a baked `imageID` (6/10), **not** `crossInfoDspDir` under `imageID=1`
  (which doesn't rasterize via injection and froze v0.13). To resume: sweep `routeDir` (+
  `symbolType` for class) under `imageID` 6/10, with per-step **distinct keys (rising `routeSeqNo`)** to
  beat the sticky slot (re-guiding the same key does not re-rasterize), photographing each.
- **U-turn glyph.** `map_dir()` currently substitutes the nearest sharp turn. Static RE suggests a
  real U-turn glyph lives under **`symbolType=2`** (glyphs 1008/1009, split by `isKeepLeft`), with
  `crossInfoDspDir` ignored for that class — but which `symbolType` value is literally a "U-turn"
  is set by the IHU nav engine (`Navi_Main.dll`, which we *do* have — see the next bullet), so
  confirming it needs either that static dig or a one-tap on-car test.
- **Name the maneuver classes statically — started 2026-12-27, in progress.** The IHU nav engine
  **`Navi_Main.dll`** (SPAIHU M-CPU Navi, ARM, in Ghidra as `/Navi_Main.dll-5e1db8`) *does* carry
  the maneuver taxonomy as C++ RTTI + strings. Recovered so far: the voice-phrase categories
  (`GoStraight`, `Turn_InclSideStreets`, `TurnAndKeep`, `Turn_At_A_T_Intersection`, `Trifurcation`,
  `Roundabout`, `TrafficSquare`, `MotorWayEntrance`, `MotorWaySplit`, `MotorWayToRamp`,
  `OverpassUnderpass`, `FerryAndCarTrain`, `Tollbooth`, …) and the `symbolType`-producer class
  family `GMP_TBTSymbolDataCreator` / `_VEN` / `_VCC` (vtables + addresses). So **"fork" =
  `MotorWaySplit`/`Trifurcation`, "merge/ramp" = `MotorWayToRamp`/`MotorWayEntrance`.** Still open:
  the exact `symbolType` **integer → name** map — decompile the `_VEN` create switch (blocked only
  by Ghidra not having defined functions at the vtable targets / the string index still building).
  Full RE map + addresses: [`source-notes/navi-engine-re.md`](source-notes/navi-engine-re.md), and the
  Ghidra plate comment at `NaviMain`@0x42ebd25c.
- **Road shield / exit number.** v0.11 and v0.12 both failed to render a shield even with the right
  family (`imageID=3/10`) and populated text. The shield is composed into a **keyed bitmap** the
  nav node supplies; our injected text doesn't synthesize one. Likely needs a **real factory
  highway capture** to get the true family code + `ThreeImagesArea` structure + `roadType`→shape
  map. Low priority — AA content has no US route shields anyway.

## Structural limits (not fixable from our side)

- **The surface split is downstream.** `PackItemsNoEnc` emits **one** chart `0xA06` over **one** TCP
  link; DimManager does no separate HUD-vs-DIM send. The split happens in the cluster/HUD
  controller (a separate Mitsubishi processor we have **not** imaged). We steer it only through the
  fields DimManager forwards (`ambRoadNum`, itemIDs) — which turned out to be enough.
- **The `:50000` display node is a black box.** Its firmware is a different ECU (not 0x1201); we
  can't RE it statically. Everything below the chart `0xA06` send is probed on-car only.
- **The `roadType`→shield-shape enum** (Interstate vs US vs state vs generic) lives in the resource
  catalog (`DTD.dll`/resource table); which value = which shape needs a sweep or on-car trial.
- **Junction view** (grey streets + blue path like the factory's rich junction graphic) is **not
  buildable** — it needs per-link intersection geometry that neither Android Auto nor the
  keyed-glyph / `ThreeImagesArea` path exposes.

## Fast arbitrary-content path (route 1 — MAPPED 2026-12-27)

Separate goal from the shipping turn-arrow: push arbitrary HUD content *fast* (the current FunctionDB
queue-14 path costs ~1 s/write). Full spec in
[`source-notes/ihu-route1-inprocess-send.md`](source-notes/ihu-route1-inprocess-send.md).

- **Route 1 = run code INSIDE `DIMManager.exe` and call `DimSvc_showDim_SendData` directly**, over
  DIMManager's own live `:50000` session — bypassing the FunctionDB handshake. The literal
  "cross-process write to the send queue" is impossible: the encode queue is a private in-process
  heap `NQueue` (not shared memory), so route 1 requires in-process code.
- **Contract is fully RE'd:** instance global `*(void**)0x165724`; connect guard
  (`*(inst+0x34)+0xb8==2 && +0xf4==1`); TbTArea seq `0x5A`; chart `0xA06` framing + inline-image
  packers; object layout (build buf `+0x58`, encode queue `+0x78`). Send must run on DIMManager's
  event-loop thread (register a 2nd NEventHandler interrupter) — a foreign thread races `+0x58`.
- **Injection = DLL plant** into one of DIMManager's 12 imports (proxy an APL-dir DLL, VBF + reboot);
  the shim exposes a named shared-mem command ring + event to AA+. Expected ~10–30 fps for small
  charts (ack-gated for large images); not scan-out video.
- **Fast image source:** `SetStringSharedMemory` / `UIDimService_SharedMemoryData` PassKey reads image
  bytes from a named shared-memory region (no disk fopen) — dispatch item-type still to pin.
- **Still unproven on-car:** whether the HUD paints an *arbitrary image* at any TbTArea itemID
  (v0.3 showed no render at itemID 2, a text slot). Route 1 makes sending fast; this is the first
  on-car test — and it needs no shim. **A de-risk test tile** (part of the private RE bench, not in
  this repo) sweeps a bundled image across TbTArea itemIDs 1..10 via the FunctionDB injector and
  photographs both screens per tap. Run that de-risk BEFORE any DLL-plant shim build.

## Alternative routes left unexplored

- **Direct framebuffer / HUD-as-display-number** scan-out (see
  [`06-telemetry-and-alternatives.md`](06-telemetry-and-alternatives.md)) — proven on the DIM, open
  on the HUD. Only worth it if the FunctionDB path hits a wall; it hasn't.
- **MITM / redirect of the `:50000` link**, or driving the HUD bus signal in VehicleFunction —
  documented in the source notes, strictly worse than the shipping path for the turn arrow.
