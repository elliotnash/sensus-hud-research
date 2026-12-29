# 06 — Telemetry (for the distance gate) & alternative routes

## Telemetry: how AA+ knows the turn is "near"

The distance gate in [`04-per-surface-split.md`](04-per-surface-split.md) needs road speed and
position. These come from the Victoria interface (`QtVictoriaIF.dll`), reverse-engineered in a
sibling telemetry project; the HUD-relevant detail is in
[`source-notes/victoria-telemetry-re.md`](source-notes/victoria-telemetry-re.md):

- **GPS / speed / heading** arrive via the **GNSS callback**. Vehicle **speed is reported in
  cm/s** (field at offset 12). Road speed is **GNSS-derived, not a CarSignal** — important,
  because it's available even when the car-bus speed signal isn't surfaced to the app.
- `CarSignal` carries other vehicle state; units and drive-mode are decoded in the note.

The HUD distance behavior is decided **upstream in the app** (AA-reported meters-to-maneuver +
GPS speed), not by any firmware threshold: there is **no distance/speed gate in DIMManager**.
`DimMgr_TbTPic_Check_DisplayGate` is presence-only, one TCP send per frame, and
`isApproachingTbT` is deserialized but never read in the arrow send path. So "show the HUD arrow
only when close" is entirely the app's call — which is why the AA-meters threshold + the
`ambRoadNum`/id8 levers are sufficient. Distance reaches the cluster only as **text**.

The three speed/distance **bands** (how many meters/seconds count as "near" at a given speed)
are the one remaining tuning task, to be set from a real drive log.

## Alternative route: direct framebuffer takeover

A parallel line of research (not the shipping path) is to bypass the TBT subsystem entirely and
**scan out our own image** on a display plane. Full detail in
[`source-notes/ihu-hud-framebuffer.md`](source-notes/ihu-hud-framebuffer.md):

- The SGX display controller is driven via `DTD.dll`. Direct scan-out takeover is **proven on the
  DIM** (AA+'s `plane.c` uses it for the live map: controller registers `0x1B6`/`0x1B7`/`0x27D`).
- Treating the **HUD as another display number** and pushing a custom image to it is the open
  question under RE. The HUD is a separate Mitsubishi processor downstream of `:50000`, so a
  framebuffer route would need a HUD scan-out surface exposed on the main SoC — not yet confirmed.

This is the invasive fallback. The FunctionDB injection path shipped first because it reuses the
factory renderer and needs no cluster-ECU firmware.

## Other fallbacks (documented, not pursued)

From the master note ([`source-notes/ihu-hud-tbt-path.md`](source-notes/ihu-hud-tbt-path.md)):

- **MITM / redirect the `:50000` link** — `AddIPAddress` alias of `198.18.24.1/32` + a WFP BLOCK
  to force DimManager to reconnect to a local listener, then impersonate the display node. Needs
  reimplementing the un-RE'd guidance protocol of an ECU we haven't imaged. Heavy.
- **VehicleFunction `UIHeadUpDisplayService`** — drive the HUD activation/status bus signal
  directly. Changes HUD state, not drawn content.

All are strictly worse than the FunctionDB path for the turn arrow and were set aside once that
path was proven end-to-end.
