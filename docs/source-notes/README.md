# Source notes — the raw RE record

> [!NOTE]
> **These are LLM-generated — a near-verbatim context dump of my Claude sessions.** They are the
> rawest material in the repo: working notes, not verified findings. Take them with a grain of salt.

These are the **primary-source reverse-engineering notes** the top-level [`docs/`](../) synthesize.
They are kept deliberately raw: dense, chronological, and written as working notes, with exact
virtual addresses, field offsets, function names and on-car run logs. When a doc in [`../`](../)
summarizes a finding, the note here is the authority for the exact number behind it.

> [!IMPORTANT]
> **Function names are our own labels.** The names used throughout (e.g.
> `DimMgr_TbTPic_Check_DisplayGate`, `UIDimService_TbTPicMng_GetWriteTblNo`) were assigned during
> our analysis in Ghidra; they are **not** symbols from the firmware. An independent reverse
> engineer may name the same functions differently. Treat the **names** as a guide and the
> **addresses/offsets** as the ground truth — and note those addresses are for one specific IHU 3.2
> firmware build and may differ on another.

## The notes

| Note | What it covers |
|---|---|
| [`ihu-hud-tbt-path.md`](ihu-hud-tbt-path.md) | **The master note.** The whole HUD TBT chain end to end, with every address/offset and the full on-car run log (v0.1 → v0.14, hud1 → hud13). The deepest record; the rest are focused extracts. |
| [`dim-tbt-picture-slots.md`](dim-tbt-picture-slots.md) | The 20-slot read-table model: keying, the async render, delete semantics, and the display gate (SEND vs DROP) — the basis of the clean transition. |
| [`ihu-hud-framebuffer.md`](ihu-hud-framebuffer.md) | The direct scan-out / framebuffer alternative route (proven on the DIM, open on the HUD). |
| [`navi-engine-re.md`](navi-engine-re.md) | The IHU nav engine (`Navi_Main.dll`) maneuver taxonomy — the fork/merge/roundabout class names behind `symbolType`. |
| [`ihu-platform-stack.md`](ihu-platform-stack.md) | The platform, SoC, ECUs, and where the extracted firmware/modules sit for Ghidra. |
| [`hud-vs-driver-display.md`](hud-vs-driver-display.md) | Why the DIM media-hack reaches the driver display but not the HUD. |
| [`ihu-route1-inprocess-send.md`](ihu-route1-inprocess-send.md) | The fast arbitrary-content path (run code inside DIMManager and call its send directly). |
| [`victoria-telemetry-re.md`](victoria-telemetry-re.md) | The GNSS/speed/heading telemetry (via `QtVictoriaIF.dll`) used by the distance gate. |

All reverse engineering here was done on firmware the owner extracted from their own car, parked,
for interoperability research. No proprietary binaries are included in this repository.
