# sensus-hud-research

> [!NOTE]
> **This is LLM-generated and essentially a context dump of my Claude sessions.** 
> Take everything here with a grain of salt and verify before relying on it.

Reverse-engineering notes — and a working demo tile — for how the **Volvo SPA "Sensus" IHU 3.2**
(the Mitsubishi VICTORIA4 head unit in e.g. a 2019 XC60) draws **turn-by-turn navigation on the
windshield Head-Up Display (HUD)**, and how to drive that HUD from your own code instead of the
factory navigation app.

The HUD turn arrow is not a bitmap an app can paint — it is a **pre-rendered factory glyph**
selected by key and by a handful of maneuver fields, rasterized inside `DIMManager` and routed,
from a *single* message, across the HUD, the driver cluster (DIM) and the center display. These
docs map that pipeline from the ground up; the [tile](tile/) proves the map on real hardware.

| ![straight](docs/images/glyph-straight.jpg) | ![right](docs/images/glyph-right.jpg) | ![left](docs/images/glyph-left.jpg) | ![slight left](docs/images/glyph-slight-left.jpg) |
|---|---|---|---|

*The HUD arrow under `routeDir` 0 / 4 / 12 / 14 — the [confirmed glyph table](docs/05-glyph-map.md),
photographed on-car.*

## What's here

```
docs/            The reverse engineering, written up (start at docs/00-overview.md)
  00..09         Transport, pipeline, message formats, the per-surface split,
                 the glyph map, telemetry, tooling, the experiment log, open questions
  images/        On-car HUD crops (EXIF/GPS stripped)
  source-notes/  The raw primary-source RE notes the docs synthesize
tile/            A standalone Homebrew/SPAppstore tile that cycles the HUD glyph
                 table with one clean, flash-free transition — the demo
```

Read [`docs/00-overview.md`](docs/00-overview.md) first — it is the reading guide for the rest.
The headline result is the **per-surface split** ([`docs/04`](docs/04-per-surface-split.md)): one
`TbTArea` injection controls the HUD and the DIM independently, field by field, which is what makes
a clean distance-gated HUD possible.

## The demo tile

[`tile/`](tile/) builds a real IHU 3.2 tile that walks the HUD arrow through the confirmed glyph
table — straight, the slight/normal/sharp turns each way, and the two roundabout exits — changing
from one glyph to the next with the **"H3" transition** the bench settled on, which never drops the
HUD out of the factory nav layout. See [`tile/README.md`](tile/README.md) to build and package it.

> [!CAUTION]
> Everything here was developed on a **single** IHU 3.2, **parked, engine on, with factory
> navigation off**, for interoperability research. The tile pokes an internal HMI IPC channel; it
> is a research demo, not a product, and it is specific to the 3.2 (do not run it on a 3.0/3.1).

## Scope & provenance

- **HUD only, and clean.** This repo is deliberately limited to the HUD turn-by-turn path. It
  contains **no dumped firmware or other proprietary binaries**, and no owner/vehicle-private data.
- **Addresses are ground truth; names are ours.** Virtual addresses and field offsets are from one
  specific IHU 3.2 firmware build. Every function *name* (`DimMgr_TbTPic_Check_DisplayGate`, etc.)
  is a label we assigned during analysis — not a firmware symbol — so another reverse engineer may
  name the same code differently. See [`docs/source-notes/README.md`](docs/source-notes/README.md).
- **Credits** for the SDK, host tooling and packaging tools are in
  [`THIRD-PARTY.md`](THIRD-PARTY.md).

## License

MIT — see [`LICENSE`](LICENSE). The third-party components the tile builds against keep their own
licenses ([`THIRD-PARTY.md`](THIRD-PARTY.md)).
