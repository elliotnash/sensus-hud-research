# 07 — Tooling, tiles, and deployment

The findings in this repo came from an on-car **test bench** of small homebrew IHU apps
("tiles"). Only one tile ships here — the **HUD Showcase** in [`../tile/`](../tile/), which
distils the result (cycle the glyph table, change it cleanly). The other bench tiles were the
private working environment and are **not** in this repo; they are listed below for context.

## The bench tiles (research history, not in this repo)

A "tile" is a homebrew IHU app (an SPAppstore package) used as the on-car test vehicle:

| Tile | PackageID | Purpose |
|---|---|---|
| injector tile | `0xD8` | **The main one.** Injected `TbTArea`/guide messages into FunctionDB queue 14 and cycled test modes on a single **Run** button. Every finding in [`04-per-surface-split.md`](04-per-surface-split.md) came from this. |
| sniffer tile | — | Read-only sniff of queue 14 during a factory maneuver — how the real `TbTArea`/guide frames were captured (`cap-0031`). |
| DIM-probe tile | `0xD6` | Connected to `198.18.24.1:50000` to probe the display link. Established that `:50000` accepts a client but perturbs the real HUD feed on connect. |
| transition bench | `0xDA` | Isolated a clean A→B transition across six strategies (see [`08-experiment-log.md`](08-experiment-log.md)). Its winner (**H3**) is what the showcase tile in this repo ships. |

The injector tile's host was a hand-rolled `QMetaObject` with exactly **5 methods**, so its UI was
a **linear cycle** — each **Run** tap advanced to the next test mode — rather than a button per mode.
This repo's showcase tile uses the same host but with just two buttons (cycle / end-nav).

## The ship: this repo's tile

[`../tile/`](../tile/) is a self-contained, buildable SPAppstore tile. See its
[`README.md`](../tile/README.md) for the full build/run story. In short:

- Cross-compiler: **clang / lld-link** targeting `thumbv7-pc-windows-msvc` (cortex-a15, WinCE7),
  driven from a `Makefile` with `python3` helpers. The toolchain is self-contained in the vendored
  OpenIHU `sdk/` (its import stub libs are generated from `sdk/spec/` on first build).
- `make` → builds `ihuhud.exe`, runs `ihu-cefix.py` (entry fixup) and `ihu-check.py` (validates the
  WinCE import table: Qt5Core/Gui/Quick + COREDLL), and assembles `build/pkg/`.
- `make vbf` → packages the car flash file `build/vbf/IHUHUDSh_v<ver>.vbf`.
- `make glyphs` → regenerates the glyph table from `tools/gen_glyphs.py` (single source of truth for
  both the C table and the QML labels).

## Install (how a version reaches the car)

- The VBF goes on a FAT32 USB stick under **`\vbf\`** (SPAppstore scans the `vbf` folder, **not** the
  stick root), then **Homebrew → Repositories → Install from USB**.
- `app.conf` carries an integer **`Version`**; **SPAppstore installs the highest integer `Version`**
  it finds. Bumping `Version` forces a reinstall of a new build.
- Each `.vbf` bundles the `exe` + the `main.qml`, so a built VBF is a self-contained snapshot of that
  version's behaviour.

## Safety notes carried into the tile

- Writes to queue 14 are **mutex-guarded, only when `syncWord==0`**, and **self-heal** on timeout
  (see [`01-functiondb-transport.md`](01-functiondb-transport.md)). The tile never leaves a stuck
  `syncWord` that would stall HMIManager.
- There is **no `ServiceProcess`** in the manifest, so the unit never starts the tile by itself — it
  runs only while the tile is open, and nothing persists.
- `198.18.24.1:50000` accepts a second client, but **merely connecting perturbs the real DimService
  HUD feed** (the arrow clears on connect). This is why the project uses **local FunctionDB injection**
  rather than touching `:50000`.
