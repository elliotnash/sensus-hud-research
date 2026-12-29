# 02 — Platform, display network, and the stock HUD pipeline

## Platform

- **Vehicle:** 2019 Volvo XC60, Volvo **SPA** platform.
- **Head unit:** Sensus **IHU 3.2**, Mitsubishi **VICTORIA4** hardware, **Windows CE 7**,
  ARM 32-bit little-endian.
- **Main SoC:** Renesas **R8A7790 / R-Car H2**. Diagnostic ECU address **0x1201**.
- Our entire firmware/Ghidra corpus is the **IHU main SoC only** (every VBF/SWDL we hold
  targets 0x1201). Other ECUs on the car are separate images we do **not** have.

See [`source-notes/ihu-platform-stack.md`](source-notes/ihu-platform-stack.md) for where the
extracted firmware and modules live for Ghidra.

## The three display surfaces (and who renders them)

- **CID / center stack** and the **DIM** driver-display scenes are rendered **locally** on
  the main CPU by **`HMIManager.exe`** (EB-GUIDE scenes, `EB_UISco::paint` / GraphicsLib
  `NCanvas`). HMIManager has **no winsock** and **no HUD surface**.
- The **HUD** turn arrow is **not** drawn by HMIManager. It is produced by **`DIMManager.exe`**
  and shipped as a rendered chart over a network link to a **separate display node**
  (see below). On this car the DIM also shows a **map with a blue route** drawn by AA+'s own
  GPU path (`plane.c`) — that map is independent of the HUD arrow.

**On-car proof of the split (user, 2026-12-27):** when the DIM probe tile connected to the
`:50000` link, the **DIM map kept rendering but the HUD arrow vanished**. So the DIM map is a
separate local path and **the HUD arrow specifically rides the `:50000` / chart-`0xA06`
feed**.

## The internal display network (MBRIDGE)

`198.18.0.0/16` is an L2 bridge (R-Car ETHER1 ↔ MOST ring, via `MBridge.dll`). From
`RES/Telematics/IPCommandBus.ini`:

| Address | Node |
|---|---|
| `198.18.2.1` | MEP1 (IHU MOST endpoint) |
| **`198.18.24.1`** | **the guidance/TBT display node** — a separate ECU we have **not** imaged |
| `198.18.32.1` | VCM gateway |
| `198.18.34.1` | IHU main OS (us, 0x1201) |
| `198.18.34.200` | 2nd IHU address (FIM.exe) |
| `198.18.48.17` | TEM |

`198.18.24.1` is referenced **only** by `DIMManager.exe` across the whole dump, and only as a
**client** (DimManager `connect()`s out to it; no bind/listen anywhere in our corpus). So the
`:50000` listener is **another on-link ECU** — most likely the DIM cluster / display
controller — whose firmware we cannot read. Static RE of that server is therefore impossible;
everything below the chart-`0xA06` send is a black box we can only probe on-car.

## The stock HUD TBT pipeline (end to end)

RE'd from firmware strings + Ghidra (module roles):

```
Guide (Navi_Main)  --ICDTbTInfoUpdated-->  HMIManager "DIM_TbTArea" statechart
      (headless EB-GUIDE statechart: Init / Calculating / ShowTbT / HideTbT)
                         |
                         |  FunctionDB RPC  funcID 0x000E0004 (TbTArea)  [+ 0x000E000D guide]
                         v
                 DIMManager.exe  (the renderer + relay; FunctionDB server, EB id 0x0E)
                         |  rasterizes the arrow glyph from its own read-table,
                         |  re-encodes as DIM chart 0xA06
                         v
                 TCP 198.18.24.1:50000   (the separate display node)
                         v
                   HUD arrow  (+ the DIM TbT area)
```

Module roles:

- **`Navi_Main.dll`** — route + guidance engine (`GDM_GuideData`, `GuideManeuverInfo`,
  `DistanceToGuidePointEvent`; region variants VOLVOSPA_US/ECE/KOR/… confirm the platform).
- **`HMIManager.exe`** — the **producer**. Its `DIM_TbTArea` scene is a headless statechart
  that aggregates upstream nav data and **calls DIMManager's FunctionDB server** (publish stub
  at `0x0022c448`: `PushFuncID(0xe0004)` → `PushArg(Header)` → `PushArg(Item)` →
  `ExecFunctionCall`). It renders CID/DIM scenes locally but has **no HUD surface** and no way
  to reach `198.18.24.1`.
- **`DIMManager.exe`** — the **server/renderer/relay**. Receives the FunctionDB call,
  rasterizes the TbT picture (incl. the HUD `.symb` atlas variant), encodes chart `0xA06`,
  and sends it over TCP to the display node. This is the binary we inject into.
- **`HMIManager`/`VehicleFunction`/`AppSettingLib`** also carry HUD activation, brightness,
  and the car-config `GetHeadUpDisplay` ("HUD fitted") flag — status/datapool plumbing, not the
  drawn image.

**The HUD and the cluster share the subsystem:** `/SD2/APL/RES/Navi/DIM_TBT/IMAGE` holds three
packed glyph atlases — `DIMTbT.symb` (cluster), **`DIMTbT_HUD-V43X.symb`** and
**`DIMTbT_LHUD.symb`** (HUD variants) — chosen per device by `TBT_ResourceTable`, HUD gated by
`GetHeadUpDisplay`. One injected `TBT_GuideInfoPackage` renders to cluster **and** HUD.

## Why the "clean app API" strategy was ruled out

`QtVictoriaIF.dll` is the app-facing Victoria interface. A full re-enumeration (2026-12-27)
found it has **no HUD setter and no maneuver/TBT setter at all**:

- `QVICIFBuiltInDIM` exposes only the **now-playing / app-item** channel
  (`RequestSetNowPlayingInfo` = 4 text + 1 picture, plus the app-item setters). That is the
  **SoundArea** family — physically separate from **TbTArea** — which is why AA+'s media hack
  can feed the DIM media area but **cannot make a turn arrow**.
- There is **no `QVICIFBuiltInHUD`**. `TbT`, `Maneuver`, `HeadUp` searches in QtVictoriaIF are
  empty (only an external read-only `GetHeadUpDisplay` import).
- `QVICIFBuiltInNavi` can command the **factory** nav (set a destination / POI search) but
  that means turning factory nav **on** and following its route — the opposite of the goal.

So the only route to the HUD arrow is the **FunctionDB → DIMManager** path
([`01-functiondb-transport.md`](01-functiondb-transport.md)), which QtVictoriaIF does not
expose. The invasive fallbacks (MITM the `:50000` link; drive the HUD bus signal directly in
VehicleFunction; direct framebuffer takeover) are documented in
[`06-telemetry-and-alternatives.md`](06-telemetry-and-alternatives.md) and the source notes.
