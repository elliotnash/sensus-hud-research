# victoria-telemetry-re

*A sibling project's RE of QtVictoriaIF.dll — where to find the IHU vehicle-telemetry API (GPS/speed/heading, CarSignal, units, drive mode, nav); road speed = GNSS, not CarSignal*

The user's sibling project **`a sibling project`** reverse-engineers **QtVictoriaIF.dll** — the same IHU vehicle-interface library AA+ binds via `qvi()` in `src/car.c`. The full RE is its **`docs/victoria-telemetry.md`**; the thin C glue is `host/victoria.cpp` / `host/victoria.h` (runtime `LoadLibrary` + `GetProcAddress` on the mangled exports). Reach for it whenever AA+ needs a car signal. Key facts (GNSS confirmed on-car 2026-12-26):

- **Road SPEED lives in the GNSS callback, NOT CarSignal.** `QVICIFLocation`: GetInstance → Initialize → SetOnEventCallback(cb) → RequestGNSSData(true). The 24-byte `QVICIF_GNSS_Info` reaches **vtable slot 1** as six u32 words by value, then `SatInfo*`, then `int n`. **speed = u16 @ byte 12 = low half of word 3, in cm/s (×0.036 → km/h; 720 = 16 mph)**; lon@0 / lat@4 (deg×3 600 000), heading@8 (0.1°). AA+ ships this as `car_speed_kmh()` for HUD distance-gating — see [ihu-hud-tbt-path](ihu-hud-tbt-path.md).
- **CarSignal** (sync `GetInfo`, 40 B @ shared region+0x2f0): carries **fuel consumption** (@24 avg, @32 instant) + a live status bitfield (@28). It does **NOT** carry road speed, gear, or fuel level — confirmed static across three drives. The Extension (14 B) is door/belt states, not gear.
- **Locale** (sync getters): `RequestGetSpeedUnit` (0 = km/h, 1 = mph), `RequestGetTemperatureUnit`. **PersonalSettings** (sync): `GetDriveMode` (T8 Pure/Hybrid/Power/…), `GetElectricParkingBrake`. **CarStat** = navigation/route/destination/ADAS (callback), not powertrain.
- **Not reachable through Victoria at all** — need DoIP/UDS to the VGM at 198.18.34.1:13400, service 0x22: live gear (PRND), the car-bus road speed, fuel tank level, HV-battery SOC, a fused standstill heading (GNSS course-over-ground is motion-only; the Sensor LocDiag is a raw yaw-rate gyro).

Mangled export names and image-relative Ghidra addresses (base 0x10000000) are in that doc; the project's Ghidra project is its `ghidra/IHU-3.2.gpr`. See [ihu-platform-stack](ihu-platform-stack.md).
