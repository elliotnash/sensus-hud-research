# IHU HUD Showcase tile

A standalone [Homebrew / SPAppstore](https://github.com/aaayd/SPAppstore) tile for the Volvo SPA
Sensus **IHU 3.2** that drives the windshield **Head-Up Display** directly from the reverse
engineering in [`../docs/`](../docs/) — not from a navigation app. It cycles the HUD turn arrow
through the **confirmed glyph table** and changes from one glyph to the next with **one clean
transition** that never flashes the HUD out of the factory nav layout.

It exists to show off two results at once:

- **The glyph map** — which maneuver fields select which arrow pictograph
  ([`../docs/05-glyph-map.md`](../docs/05-glyph-map.md)).
- **The clean turn-to-turn transition** — the "H3" strategy the bench settled on
  ([`../docs/08-experiment-log.md`](../docs/08-experiment-log.md)).

> [!CAUTION]
> This tile pokes an internal HMI IPC channel on a car. It has only ever been run on **one**
> IHU 3.2, **parked, engine on, factory navigation OFF**. It is a research demo, not a product.
> Read [Homebrew's own warnings](https://github.com/aaayd/SPAppstore#readme) first. Do not install
> it on an IHU 3.0 or 3.1.

## What it does

Two buttons, each a worker that drives FunctionDB queue 14 and logs every step to the USB stick:

- **Cycle glyphs** — walks the HUD arrow through the glyph table: **straight → slight/normal/sharp
  right → sharp/normal/slight left → roundabout exit right → roundabout exit left**, ~2 s on each,
  changing with the H3 cross-fade (below). The last glyph stays up; tap again to repeat.
- **End nav / clear** — leaves the nav layout and clears the read-table slots (reset after a run).

The glyph set is generated from [`tools/gen_glyphs.py`](tools/gen_glyphs.py) into
[`probe/glyph_table.h`](probe/glyph_table.h) (C) and the label array in
[`qml/main.qml`](qml/main.qml), so the two can never drift (`make glyphs`).

## The RE model it's built on

Full write-up: [`../docs/`](../docs/), especially
[`../docs/source-notes/dim-tbt-picture-slots.md`](../docs/source-notes/dim-tbt-picture-slots.md).
In short:

- The HUD arrow is a **pre-rendered factory glyph**, not a bitmap. The cluster rasterises it from the
  maneuver fields of a **guide** (`DimTbTCreatePicture`, funcID `0x000E000D`): `symbolType` (class) and
  `routeDir` (angle, 22.5°/step CW) under a baked `ThreeImagesArea.imageID = 6` (a family that
  rasterises via injection). This tile replays that guide and varies only those fields.
- Pictures live in a 20-slot **read-table keyed by `(routeSeqNo, crossNo)`**. A guide enqueues an
  async render (≤500 ms poll) that persists; a repeated key is **not** re-rendered; **delete**
  (`DimTbTDeleteRoutePicture`, `0x000E000F`) clears **every** slot with `routeSeqNo ≤ arg`, so a
  rising `routeSeqNo` double-buffers cleanly.
- The **display gate** (`DimMgr_TbTPic_Check_DisplayGate`) decides SEND vs DROP for a **TbTArea**
  (`0x000E0004`): a trailer `crossNo == 0xFFFFFFFF` is always sent (an arrow-less "neutral" that still
  holds the nav layout); a real keyed arrow is sent only once its slot is rasterised, else **dropped**
  → the HUD falls out of the nav layout (the per-turn flash). A sent frame is sticky (no timeout).

## The transition (strategy "H3")

The flash happens whenever the shown frame is torn down before a valid replacement is confirmed on
screen. H3 never does that:

1. render the **new** glyph on a **fresh, higher** key, while the old arrow is still shown;
2. **hold** (re-assert) the old arrow until the new one has had time to rasterise;
3. **switch** the shown trailer to the new, now-rasterised slot — no neutral, no drop;
4. only **then** delete the old slot (delete `≤ old` spares the higher new one).

The cycle is just that step applied in a rolling double-buffer across the whole table. Only the
**wire formats** (the byte layouts DimManager accepts) come from captures; the sequencing and timing
are derived from the model above. All on-screen text is synthetic (the glyph labels).

## Build

```
make glyphs     # (optional) regenerate the glyph table from tools/gen_glyphs.py
make            # -> build/pkg (exe, qml, icons, manifest)
make vbf        # -> build/vbf/IHUHUDSh_v<ver>.vbf  (Homebrew > Repositories > Install from USB)
```

Needs `clang` + `lld-link` + `python3`. The toolchain is self-contained in the vendored
[`sdk/`](sdk/) (OpenIHU SDK, MIT); its import stub libs are generated from `sdk/spec/` on first build
(not committed). Targets the Cortex-A15 of the IHU 3.2. Exe `ihuhud.exe`, PackageID `0xDB`.

## Driving it (on-car, parked)

1. PARK, engine on, a FAT32 USB stick in, **factory nav OFF**.
2. Open the tile. Tap **Cycle glyphs** and watch the windshield HUD step through the arrows.
3. Each change should stay in the nav layout — no flash, no stale arrow. Tap **End nav** to reset.
4. The run log is in `\hud-showcase\run-NNNN\showcase.txt` on the stick.

## Safety

Takes the real queue mutex so its write never tears HMIManager's, writes only when no call is
pending, and restores the queue if the server doesn't consume a call — so it cannot leave the
HMI↔cluster link blocked. There is **no `ServiceProcess`** in the manifest, so the unit never starts
it by itself: it runs only while the tile is open, and nothing persists. A reboot clears anything
unexpected. **PARKED use only.**
