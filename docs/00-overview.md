# 00 — Overview & reading guide

## The goal

A 2019 Volvo XC60 (SPA platform, Sensus **IHU 3.2**) has three display surfaces:

- **CID** — the center touchscreen (center stack display).
- **DIM** — the 12.3" digital driver cluster behind the wheel.
- **HUD** — the windshield head-up display (projected virtual image).

The open-source **Android Auto+ (AA+)** app already paints Android Auto turn guidance
onto the **DIM** by piggybacking the media "now-playing" channel (see
[`source-notes/hud-vs-driver-display.md`](source-notes/hud-vs-driver-display.md)). The
objective of this work is to also reach the **HUD** — show AA turn-by-turn on the
windshield as the factory nav does, **with factory navigation turned off**.

All testing was done **parked, engine on**, and photographed on the real HUD/DIM. A
privacy-cropped subset of those photos — tight on the HUD glyph — is in
[`images/`](images/). Nothing here was validated while driving.

## The headline result

The HUD turn arrow is **not** a bitmap the app can hand over. It is a factory glyph the
cluster/HUD controller renders from structured maneuver fields that arrive over an
internal network link. But AA+ **can** inject those structured fields locally, as a
synchronous RPC into the renderer process (`DIMManager.exe`), and that one injected
message drives **both** the DIM turn and the HUD.

The project's central discovery is that a single such message is **split across the two
surfaces by field**, so the HUD and the DIM can be controlled independently from one
frame:

| Element | Fed by | Lever to blank it |
|---|---|---|
| HUD turn arrow (pictograph) | the keyed glyph items + `ambRoadNum` | `ambRoadNum = 2` |
| HUD text banner | `itemID 8` (the combined "`<dist> <road>`" string) | leave id8's name empty |
| DIM "Next:" banner text | `itemID 1/2/3` (Next: / distance / road, separately) | — (keep these) |
| DIM turn arrow | the guide's `ManeuverIcon` direction | — (independent) |

This gives a clean **distance gate**: when the turn is far, send `ambRoadNum=2` + empty
id8 → the **windshield is clear** while the **DIM keeps the turn**; when the turn is
near, send `ambRoadNum=0` + full text → the turn shows on **both**. This shipped in AA+
as `hud_far()` / `hud_arrow()` (`AndroidA_v3.1.2-hud7`, Version 106).

See [`04-per-surface-split.md`](04-per-surface-split.md) for the proof and the exact recipe.

## How we got there (one paragraph)

Factory nav off, the "clean app API" route was ruled out — `QtVictoriaIF.dll` exposes no
HUD or maneuver setter at all ([`02-stock-hud-pipeline.md`](02-stock-hud-pipeline.md)).
The stock path was traced in Ghidra end-to-end: the nav **Guide** server → **HMIManager**'s
headless `DIM_TbTArea` statechart → a FunctionDB RPC (`funcID 0x000E0004`) to
**DIMManager.exe** → DIMManager rasterizes the arrow and ships a **chart `0xA06`** TCP
message to the display node at **198.18.24.1:50000** → HUD. AA+ injects at the middle
arrow of that chain by writing the RPC into DIMManager's shared-memory queue directly
([`01-functiondb-transport.md`](01-functiondb-transport.md)). On-car tiles then mapped
the message's fields to the two surfaces ([`04-per-surface-split.md`](04-per-surface-split.md)).

## Map of the docs

| Doc | Covers |
|---|---|
| [`01-functiondb-transport.md`](01-functiondb-transport.md) | FunctionDB RPC over shared-memory **queue 14**: the handshake, the wake event, the safe self-healing write path. How AA+ actually gets a message into DIMManager. |
| [`02-stock-hud-pipeline.md`](02-stock-hud-pipeline.md) | The platform, the ECUs, the display network, and the full stock HUD TBT pipeline (modules + render locus). Why the clean-API strategy was ruled out. |
| [`03-message-formats.md`](03-message-formats.md) | The wire formats: the `TbTArea` arrow (143-word item model), the guide (`DimTbTCreatePicture`), item types, and the downstream chart `0xA06`. |
| [`04-per-surface-split.md`](04-per-surface-split.md) | **The headline finding.** How one message splits across HUD vs DIM, the `ambRoadNum` + `itemID-8` levers, the on-car proof, and the final near/far recipe. |
| [`05-glyph-map.md`](05-glyph-map.md) | The keyed glyph subsystem (`TbTPicMng`), why a custom bitmap can't become the arrow, and the **mostly parked** effort to map which lever selects which arrow pictograph (the roundabout exit case is solved). |
| [`06-telemetry-and-alternatives.md`](06-telemetry-and-alternatives.md) | GPS/speed/heading telemetry used for the distance gate, and the direct-framebuffer takeover as an alternative route. |
| [`07-tooling-and-deploy.md`](07-tooling-and-deploy.md) | The test tiles, the build toolchain, VBF packaging, install-by-version, and probe runtime gotchas. |
| [`08-experiment-log.md`](08-experiment-log.md) | Chronological log of the on-car tile runs (v0.1 → v0.14) and the AA+ integration arc (hud1 → hud8). |
| [`09-open-questions.md`](09-open-questions.md) | What's unresolved or parked, and the cheapest next step for each. |

The deepest primary detail — exact addresses, offsets, Ghidra function names — lives in
[`source-notes/`](source-notes/), especially the master note
[`source-notes/ihu-hud-tbt-path.md`](source-notes/ihu-hud-tbt-path.md). When a doc here
summarizes, that note is the authority.
