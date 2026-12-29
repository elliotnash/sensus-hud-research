# 05 — The glyph map (which lever selects which arrow) — PARKED

Separate from *whether* the HUD arrow shows (`ambRoadNum`, solved in
[`04-per-surface-split.md`](04-per-surface-split.md)) is the question of *which* arrow
pictograph it shows — left vs right vs straight vs U-turn vs the various fork/ramp glyphs.
That mapping is **mostly parked**: partially explored, with the known-good lever identified but the
full glyph table not yet swept. One case *is* solved off a logged drive — the **roundabout exit
selector** (below); the forward-turn / fork / ramp catalogue stays parked. This doc records what we
know so it can be resumed.

## The arrow is a keyed factory glyph, not a bitmap

The HUD/cluster arrow is a **pre-rendered glyph** from the `.symb` atlases
(`DIMTbT_HUD-V43X.symb` / `DIMTbT_LHUD.symb`), referenced by key — **not** a bitmap the
message carries:

- `TbTArea` items with `type 0x21..0x2F` (`SetStringTbTImage`) fetch the glyph via
  `GetReadTblNo(routeSeqNo@item+0x20, tbtInfoCrossNo@item+0x24)` → `GetReadTblPicData` from
  **`UIDimService_TbTPicMng`** (a 20-entry read-table, stride 168 B, keyed by
  `routeSeqNo`/`crossNo`).
- That read-table is filled **only** by the live factory-nav worker
  (`UIDimService_TbTThread_StartThread` → `TbTCreateManeuver`), which builds the glyph from a
  maneuver **type code** and stores it under the live route's key.
- With factory nav **off**, `GetReadTblNo` returns `0xFFFFFFFF` → length 0 → **blank** for any
  key we invent. This is why the probe's first arrow attempts drew nothing.

**Custom bitmaps don't work either.** A `type=2` (`SetStringImage`) item makes DIMManager
`fopen` + embed our own PNG/BMP/JPEG, and the bytes *do* reach the display node — but on-car
(v0.3) the node **did not render** a custom image (or a built-in `type=0xFF` icon) at a TbT item
slot, while **text** renders there. The display routes by **itemID**: the arrow lives at a glyph
itemID via the keyed mechanism, so a free-form image at a text slot is ignored.

## The lever that does work

Because AA+ replays a **real captured guide** (`DimTbTCreatePicture`, `funcID 0x000E000D`), the
read-table *does* get populated under the captured route's key — so the keyed glyph items
resolve. The arrow **direction** is then selected by guide scalars, not by inventing keys:

- The working lever is **`routeDir`** (guide word 72) under a **baked `imageID`** (the captured
  guide's `symbolType`/picture family, e.g. 6 or 10).
- **`imageID` values 1 and 7 do NOT rasterize via injection** — sweeping `imageID=1` is what
  froze the v0.13 display (see below). So the sweep must vary `routeDir` under a baked imageID
  (6/10), not `crossInfoDspDir` under imageID 1.
- The live `ShowTbT_DIMTbTPicFin` trace shows the picture selection as `Param:(3, variant, picId,
  -1)` with `picId ∈ {45939, 45941}` and `variant ∈ {1,2,6,7}` — i.e. a layout/variant plus a
  picture id from the HUD atlas.

## Confirmed `routeDir` table (photographed on-car)

The v0.9 sweep held `symbolType 1` under the baked `imageID 6` and stepped `routeDir` (guide word
72) across one turn, parked, photographing the HUD each time. These are tight crops of the real HUD
projection (the green glyph, the `0 mph` readout, the `100 ft NW 31st St` banner and the speed-limit
tag are all HUD; the hedge and curb behind are the windshield view). `routeDir` steps **22.5° CW**;
the confirmed cells are:

| | | |
|---|---|---|
| ![straight](images/glyph-straight.jpg) | ![slight right](images/glyph-slight-right.jpg) | ![right](images/glyph-right.jpg) |
| `routeDir 0` — straight | `routeDir 2` — slight right | `routeDir 4` — right |
| ![sharp right](images/glyph-sharp-right.jpg) | ![sharp left](images/glyph-sharp-left.jpg) | ![left](images/glyph-left.jpg) |
| `routeDir 6` — sharp right | `routeDir 10` — sharp left | `routeDir 12` — left |
| ![slight left](images/glyph-slight-left.jpg) | | |
| `routeDir 14` — slight left | | |

`routeDir 8` is the 180° slot but renders **straight-up, not a U-turn glyph** (the U-turn
pictograph is selected elsewhere — still open). These eight are exactly the glyphs the showcase
tile ([`../tile/`](../tile/)) cycles.

## Roundabout exit selector (solved — AA+ hud8)

The one glyph case that *is* mapped is the **roundabout exit arrow**, settled from a logged hud7
drive (no tile needed):

- The roundabout glyph is `symbolType = 0x10` (guide word 70); its **exit arrow direction is taken
  from `routeDir`** (guide word 72) — the same 22.5°/step CW scale as a normal turn, not a separate
  field.
- Android Auto carries the exit as a **bearing** in `AA_EV_EXIT` (the angle field); the drive log
  tied exit 1 / 2 / 3 to angle **90 / 180 / 270**.
- So `routeDir = round(heading_change / 22.5) mod 16`, with `heading_change = 180 - angle` for a
  right-side (US / `ROUND_RIGHT`) roundabout, mirrored for `ROUND_LEFT`. Verified on the log:
  **90 → routeDir 4** (exit right), **180 → routeDir 0** (straight through), **270 → routeDir 12**
  (exit left).

This replaces the old `map_dir()`, which hard-coded `routeDir` 4/12 and so drew a ~90° exit for
*every* roundabout. Shipped in AA+ **hud8**; pending a confirm drive.

## Straight / continue / depart (`routeDir 0` — confirmed)

Straight-up is a real rendered glyph: the v0.9 sweep photographed `routeDir 0 = straight`. For
continue-straight, depart and merge, inject the keyed-glyph path with **`symbolType 1`,
`routeDir 0` and `crossInfoDspDir 0`**. Straight sits at index **0** in *both* selectors — the HUD
arrow (`routeDir`) and the DIM 55-row lookup (`crossInfoDspDir` sector 0 → straight glyph 1003) —
so setting both to 0 renders straight on both surfaces and is robust to the still-open question of
*which* field the HUD actually keys on (`routeDir` vs `crossInfoDspDir`; they coincide at 0).

There is **no missing-glyph problem** for straight. The diagnostic note elsewhere (`er1
GetReadTblNo error` — "expect on a straight maneuver") means the *app isn't emitting a keyed arrow*
for that segment, so its read-table slot is never filled — **not** that the atlas lacks a straight
glyph. Inject a guide with `routeDir 0` and the glyph rasterizes and the gate passes.

**Merge** has no confirmed *dedicated* glyph yet. Which `symbolType` value means "merge" is decided
by the IHU navigation engine **`Navi_Main.dll`** (launched by `Navi.exe`, with a separate
`route.exe`) — which **is** in our dumps and loaded in Ghidra (`C_main-os` carve, ~34 MB, with its
MSVC C++ symbols). The taxonomy is now partly recovered (see [`09-open-questions.md`](09-open-questions.md)):
the engine's fork/merge maneuvers are `MotorWaySplit` / `Trifurcation` and `MotorWayToRamp` /
`MotorWayEntrance`, produced by the `GMP_TBTSymbolDataCreator` family — but the exact `symbolType`
integer for each is still being decompiled. Until then, use straight-up, or the nearest confirmed
*bear* glyph (`routeDir 2` slight-right / `14` slight-left) when AA gives the merge a side.

## v0.13 on-car result (why it's parked)

The v0.13 tile swept ~20+ arrow glyphs including U-turns. On-car: **glyph 0 rendered, glyph 1
rendered, then every glyph after stayed stuck on glyph 1** and the display froze. Diagnosis:
the sweep drove `imageID=1` (which doesn't rasterize via injection), and the **sticky-display
model** (below) held the last good frame. The user chose to pivot to the per-surface/distance
work first and return to the glyph map later. Logs exist for that run; screenshots were not
taken (too dark).

## The sticky-display model (important for any sweep)

The cluster/HUD holds the **last frame that passed the display gate** until a newer passing frame
replaces it — there is no layout timeout. The display gate (`DimMgr_TbTPic_Check_DisplayGate`)
is **presence-only**: `crossNo == 0xFFFFFFFF` → show always; otherwise it requires a **rasterized
glyph** for `(routeSeqNo, crossNo)`. A keyed arrow whose glyph isn't yet rasterized is **dropped**
(the guide fills the read-table ~500 ms later via a poll). So a sweep that keys arrows faster than
they rasterize, or that uses a non-rasterizing `imageID`, will appear to "stick" on the last
glyph that made it through — exactly the v0.13 symptom.

**A corollary for the app side (from a logged hud7 drive):** because the layout is sticky with no
timeout, an *immediate* deactivate on the first not-guiding tick makes the whole nav layout blink.
The phone drops guidance state mid-route more than expected — AA nav `0x8003` **state 2** (neither
`1` guiding nor `3` rerouting) fired **11 times** on one drive (0.4–13 s each), on reroutes, on a
tap of the phone's map, and as plain transients. State 2 is a **real transient, not a route end**,
so AA+ now waits a **3 s grace** before tearing the layout down (hud8) — no cluster change needed.

**What actually drops the HUD out of nav (the gate model, from the `0x2f0d8` decompile + on-car drives).**
It is **not** glyph-presence, **not** `ambRoadNum`, and **not** the delete — all disproven on-car (the
bare neutral stayed nav in hud7; `ambRoadNum=2` frames were nav in v0.12/v0.14). A *sent* TbTArea holds
nav regardless of its content. The real lever is the display gate `DimMgr_TbTPic_Check_DisplayGate`
@0x2f0d8 = **SEND vs DROP**: it sends a `crossNo 0xFFFFFFFF` neutral unconditionally (nav holds), but
**drops** a *keyed* arrow whose `(routeSeqNo, crossNo)` slot hasn't rasterized yet — and while nothing
is sent, the HUD falls out of nav. So the per-turn flash is a keyed arrow pointed at a not-yet-rendered
slot (the v0.7/v0.8 cold-start race). The expected fix — mask every swap with a `0xFFFFFFFF` neutral and
arm the keyed arrow only after the `HUD_RENDER_MS` render delay (the hud7 model) — shipped as **hud12 and
STILL flashes on a tight city route** (user drove it, 2026-12-28), so the same-slot mask+delay is necessary
but **not sufficient**. A standalone transition bench (the ancestor of this repo's [`../tile/`](../tile/README.md))
is now isolating a clean A→B swap across six strategies (same-slot timing variants, two-slot cross-fades,
and a pre-rendered pure swap); a cluster-side re-layout on the glyph switch is still an open sub-cause
(that ECU is not in Ghidra). `ambRoadNum` only picks the HUD pictograph **sub-image**, never the layout.

**Decompiled slot model (2026-12-27).** The read-table is **20 slots keyed by the `(routeSeqNo,
crossNo)` pair** (`UIDimService_TbTPicMng_GetWriteTblNo` @0x376fc). A repeated key **reuses** its slot
and is **not** re-rasterized — so a fresh key is required to force a redraw. Delete
(`UIDimService_TbTPicMng_ClearTblSeqNo` @0x3837c) wipes **every slot with `routeSeqNo <= arg`**, not a
single key. A naive rising-`routeSeqNo` **double-buffer** was tried (hud11) to swap glyphs, but a *fresh* key
re-creates the cold-start race (the new slot needs the ~500 ms render poll, and the gate drops the arrow until
then → non-nav flash). AA+ currently swaps glyphs the **hud7 way** (hud12): one reused key `0xB3BB`, a
`0xFFFFFFFF` neutral masking the delete+re-guide, and the keyed arrow armed only after `HUD_RENDER_MS` — but
that **still flashes** on a city route, so the bench is retrying the double-buffer *done right* (hold the old
rasterized arrow, or a neutral, until the new higher-keyed slot has rendered, then switch) alongside a
pre-rendered pure swap.
All three functions are annotated + saved in the shared Ghidra project (`GetWriteTblNo` @0x376fc,
`ClearTblSeqNo` @0x3837c, `TbTPicQueue_ClearSeqNo` @0x390e0; CreatePicture handler @0x17d14).

## How to resume

- Sweep **`routeDir`** (guide word 72) under a **baked `imageID` (6 or 10)**, not `imageID 1/7`.
- Beat the sticky slot: per-step **delete + re-guide**, or use **distinct keys** per glyph so a
  not-yet-rasterized frame can't masquerade as the previous one; allow ~500 ms between the guide
  and the arrow so the read-table is populated before the gate checks.
- Photograph each step (the v0.13 run had logs but no photos).

This repo's showcase tile ([`../tile/`](../tile/)) cycles the **confirmed** `routeDir` glyphs
(straight, the slight/normal/sharp turns each way, and the two roundabout exits) under the baked
`imageID 6`, generated from [`../tile/tools/gen_glyphs.py`](../tile/tools/gen_glyphs.py) into
`tile/probe/glyph_table.h`. The full glyph *sweep* above (the forward-turn / fork / ramp catalogue
under varying `imageID`/`symbolType`) is the parked work that tile does **not** yet do.
