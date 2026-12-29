# 08 — Experiment log

Chronological record of the on-car tile runs (the `IHUTbTIn_vX.Y.Z` injector tiles) and the
AA+ integration builds (`AndroidA_…-hudN`). All tests were **parked, engine on**. Photos are in
[`images/`](images/) by version; the blow-by-blow with Ghidra addresses is in
[`source-notes/ihu-hud-tbt-path.md`](source-notes/ihu-hud-tbt-path.md).

## Tile versions (the RE bench)

| Ver | What it tested | On-car result |
|---|---|---|
| v0.1 | First inject attempt (REPLAY "Calculating" + a hand-built TURN). | **Transport failed** — fired only `FUNCWAIT_14`, the server never woke (`syncWord` stuck at 1). Root cause: must fire `EVHANDLER_EVNAME_DIMMANAGER.EXE`. |
| v0.2 | Wake-event discovery + the full 1→2→4→0 flip + self-heal. | **Transport + rendering solved.** REPLAY put the HUD into nav layout and showed "Calculating…" on the DIM. One injected `0x000E0004` drives both surfaces. |
| v0.3 | Custom PNG (`type=2`) and built-in icon (`type=0xFF`) at a TbT item slot. | **Negative.** Custom image / icon do **not** render at an item slot; **text does**. The arrow is a keyed glyph, not a bitmap; the display routes by itemID. |
| v0.4 | Capture a matched guide+arrow pair, then replay. | Capture worked but saved guide and arrow independently → mismatched keys → replay blank. Led to the matched-key model. |
| v0.5 | Tighter capture gate (`syncWord`-timed). | Too lossy — never caught a guide. (The guide `funcID 0x000E000D` was later recovered from old v0.4 captures, no new drive.) |
| v0.6 | **REPLAY-PAIR**: a real captured guide + arrow baked into the exe, same key. | **★ The whole goal proven feasible.** A real arrow glyph + text rendered on **both** HUD and DIM, **factory nav OFF**, parked. (`images/` loose `injector_replay_pair_*`.) |
| v0.7 | Direction sweep via `crossInfoDspDir`, cold. | Nothing rendered (all dispatched). Cold-start **timing race**: the arrow was sent 200 ms after the guide, before the ≤500 ms render-thread poll rasterized the glyph. |
| v0.8 | Timing fix (guide → `Sleep(1000)` → arrow → `Sleep(500)` → arrow), shared key. | **★ Cold-start fixed** + a key finding: the **HUD** arrow ignores `crossInfoDspDir` (that drives the **DIM** arrow) and is driven by **`routeDir`/`symbolType`/`connectDir`**. (`images/`) |
| v0.9 | Sweep **`routeDir`** 0..15 on the HUD. | **★ HUD direction table complete.** `routeDir` = turn angle, 22.5°/step CW: 0=straight, 2=slight-R, 4=right, 6=sharp-R, 8=straight (U-turn has no glyph), 10=sharp-L, 12=left, 14=slight-L. The HUD arrow was now fully RE'd. (`images/`) |
| v0.10 | Lane-bar sweep (`LaneInfo`). | **★ Lane bar fully RE'd.** `laneCnt` = cells; `C[i]` = white available-direction bitmask (0x01 straight … 0x80 slight-L); `E[i]=1` highlights a lane cyan; `D[i]` = its route-arrow. `laneCnt=0` hides it. (`images/`) |
| v0.11 | Road shield / exit number via `RoadNumberIcon`/`ExitNumberIcon` text. | **Negative.** No shield/exit on either surface. The shield is **maneuver-family-gated** (`imageID` must be 3/10), not just the text fields. |
| v0.12 | Shield via the right family (`imageID=10/3`) + `ambRoadNum` sweep. | Shield **still** didn't render (needs a keyed shield bitmap the nav node supplies), but **★ the per-surface arrow lever showed up**: `ambRoadNum=2` blanked the **HUD** arrow while the **DIM** kept it. (`images/`) |
| v0.13 | Glyph-map sweep (54 glyphs, all classes, via `imageID=1`). | **Froze** — `imageID=1` (the simple-turn builder) doesn't rasterize via injection, so the sticky display stuck on the last good glyph. Wrong lever; **glyph map parked** (see [`05-glyph-map.md`](05-glyph-map.md)). |
| v0.14 | **Per-surface text map**: hold guide constant, sweep text-item subset + `ambRoadNum`. | **★ The text split solved** (user-confirmed). `var2` = far frame. **HUD text = itemID 8; DIM text = itemIDs 1/2/3.** (`images/`; see [`04-per-surface-split.md`](04-per-surface-split.md)) |

## AA+ integration (the shipping app)

`src/hud.c` in the Android Auto+ repo ports the injector's transport (`do_inject`) into a polling
thread that reads live AA maneuver data and injects guide + arrow per update.

| Build | Change | Result |
|---|---|---|
| hud1–hud2 | First `hud.c`: baked guide with `map_dir()` → `routeDir`, live distance/road text, fixed key. | **Driven on-car and works** — straight/left/right glyphs + text tracked the live route. First-turn flicker from the cold-start race. |
| hud3 | Sticky-display rework: delete slot → guide → neutral (`crossNo=0xFFFFFFFF`) → heartbeat keyed arrow. | Nav layout holds the whole route; no wrong-direction flash. (Fixed the "previous turn's direction" and "non-nav between turns" bugs.) |
| hud4 | `hud_deactivate()` at route end; neutral-before-delete to kill a blink. | Route-end deactivation confirmed working on-car. |
| hud5 | **Distance gating**: carry AA metres (`0x8005`/`0x8007`) + road speed from the GNSS stream; gate the arrow by `distance ≤ hud_near_m(speed)`. | Three speed bands (150/500/1600 m) as first guesses, tunable from the log. |
| hud6 | **`ambRoadNum` lever**: far → `ambRoadNum=2` (HUD arrow blank, DIM keeps it). | Correct, but the HUD far frame still showed the distance **text** (= v0.14 `var1`). |
| **hud7** | **`hud_far()`**: `ambRoadNum=2` **and** empty `itemID 8`, keeping id1/2/3 for the DIM. Neutral drops id8 when far too. | **★ Completes the distance-gated HUD.** Far = clear windshield + DIM turn; near = turn on both. Version 106. |
| **hud8** | Roundabout exit arrow from `routeDir` (`symbolType 0x10`) via the `AA_EV_EXIT` bearing; a 3 s guidance-state grace before teardown. | **★ Roundabout exits now point to the correct exit** (was a hard-coded ~90°). The stray blink / fall-back to the plain layout is fixed — root cause was AA nav **state 2** (a transient non-guiding state, not a route end), not the render gap. Pending a confirm drive. |
| hud9 | Straight / continue / depart / merge now render a glyph: `map_dir` routes them through the keyed path as `symbolType 1` + `routeDir 0` + `crossInfoDspDir 0` (`has_glyph`); only arrive/ferry stay text-only. | Version 108, **held off the stick** until the hud8 drive finishes (108 would override 107). Pending a confirm drive. |
| hud10 | Removed the per-maneuver `DeleteRoutePicture`, guessing the delete caused the per-turn drop. | **Wrong guess — reverted.** Removing the delete did *not* fix the flicker; it only left the glyph stale (which separately confirmed `CreatePicture` does **not** re-rasterize on an existing key). The per-turn drop is a gate-drop of an un-rasterized keyed arrow, not the delete — see hud12. Version 109, superseded. |
| hud11 | **Double-buffer** (rising `routeSeqNo`, crossNo fixed 1): guide the new glyph into a *fresh* slot, switch the arrow at `HUD_RENDER_MS`, then `DeleteRoutePicture(new-1)`. Built on the (wrong) "neutral/no-glyph → plain" theory. | **Did NOT fix it — reverted (user drove it).** A *fresh* key re-creates the v0.7/v0.8 cold-start race at every maneuver: the new slot needs the ~500 ms render poll, and the gate drops the keyed arrow until then → the HUD leaves nav. Both "no-glyph → plain" and "ambRoadNum=2 → plain" were disproven on-car. Version 110, superseded by hud12. |
| **hud12** | Reverted `src/hud.c` to the **hud7 model**: one reused key `0xB3BB`, a `crossNo 0xFFFFFFFF` neutral (the gate always sends it) masks the delete+re-guide, keyed arrow armed only after `HUD_RENDER_MS`; kept the state-2 grace (non-guiding path only). | **Still flashes on a city route (user drove it, 2026-12-28) — NOT a confirmed fix.** The DisplayGate (`0x2f0d8`) SEND-vs-DROP model still holds, but the same-slot neutral-mask + `HUD_RENDER_MS` delay does not kill the per-turn flash: on a tight route the HUD still drops out of nav at a direction change and the OLD glyph flashes briefly. So hud12 is the **current baseline**, not the answer. hud.c is held at the hud12 behaviour while the cause is isolated on a standalone transition bench (the ancestor of this repo's [`../tile/`](../tile/README.md)) that drove six A→B transition strategies. Open sub-causes: (a) the keyed arrow armed before its slot rasterizes → gate drop; (b) a stale glyph in the reused slot; (c) cluster-side re-layout on a glyph switch (that ECU is not in Ghidra). Version 111, on the stick. |

## Bench: the transition tile drive (`ihu-tbt-transition` v0.1, user drove 2026-12-28)

A standalone bench tile (PackageID 0xDA, `ihutbttr.exe`) built from the DIMManager RE, six A→B strategies, one per button. Drive result:

| Button | Strategy | On-car result |
|---|---|---|
| **H0** | CONTROL — byte-/order-faithful hud12 same-slot burst (neutral → delete → guide → arm @1200 ms), incl. the straight-depart pre-seed | **Clean — never left nav.** Only the expected ~1 s arrow-blank while the new glyph renders. |
| H1 | same slot, arm after a longer render wait (2.8 s) | not individually reported by the user — no result to cite |
| H2 | same slot, guide-then-mask | — |
| **H3** | **X-fade, hold old arrow**: render B on a FRESH higher key, keep the old rasterized arrow shown, switch only after B rendered, delete the old slot LAST | **Clean AND killed the arrow-blank.** Recommended for hud.c. |
| H4 | X-fade with a neutral bridge | — |
| **H5** | pre-render both slots, pure trailer swap | **Clean AND killed the arrow-blank.** |
| H6 | end-nav / reset | utility |

**What it proved:** the per-turn non-nav flash is **NOT the TbT sequence or its timing** — H0 replays hud12's exact burst on the same car and never flashes. The flash is **environmental** (idle vs loaded DimManager). Leading explanation: the same-slot burst retires the old arrow (neutral mask + delete + re-key) and depends on the `0xFFFFFFFF` neutral being promoted to the shown frame *before* the delete/re-key lands; display path and picture path are different DimManager subsystems with no ordering guarantee, so under load there's a one-frame gap (old slot gone, neutral not yet landed) → cluster drops to non-nav. The rule: **the flash happens whenever the shown frame is torn down before a valid replacement is confirmed on screen.** H3/H5 win because they never do that. **Next:** the fork SHIPPED H3 as hud13 (hold-old-arrow + rising key + deferred reap: HUD_SWITCH_MS 3500, HUD_REAP_MS 1000, per-tick re-assert), with per-inject logging to confirm on the next drive. See [`09-open-questions.md`](09-open-questions.md).

## The arc in one line

v0.1–0.2 proved we can inject and render → v0.6 proved a real arrow with nav off → v0.8–0.9
mapped the HUD direction → v0.10 the lane bar → v0.12/v0.14 the per-surface split → shipped as a
distance-gated HUD in AA+ hud7, with roundabout exits and the state-2 layout blink fixed in hud8. The
per-turn non-nav flash proved NOT to be the sequence at all: the bench's faithful hud12 replay (H0) is
clean on the same car, so the flash is environmental (loaded vs idle DimManager) — a frame-gap when the
shown arrow is retired before its replacement lands. The bench's **H3 (hold the old arrow, cross-fade to a
fresh key, delete last)** and **H5 (pre-render both, pure swap)** both drove clean and killed the
arrow-blank; **H3 shipped as hud13** (rising-key cross-fade + deferred reap, `AndroidA_v3.1.2-hud13`, ApplicationVersion 112), pending the confirming drive.
Shields/exits (v0.11) and the full forward-turn glyph catalogue (v0.13) are what's left on the shelf.
