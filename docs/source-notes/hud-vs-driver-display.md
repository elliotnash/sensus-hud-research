# hud-vs-driver-display

*HUD" (windshield head-up display) vs the DIM driver display are different screens; HUD is unimplemented, DIM nav piggybacks on Volvo's factory Navi*

In Sensus/Volvo terms, "HUD" and "driver display" are two different screens, and the community keeps them strictly separate:

- **HUD** = the windshield head-up display. Across both the OpenIHU (CarPlay) and Aurora Discords it is **repeatedly requested but NOT supported** — a wishlist/roadmap item, blocked partly on nobody having a HUD-equipped car to test. No windshield-projection code or protocol work exists anywhere (repo branches, 5 forks, PRs, or Discord, as of 2026-12-26). The native-app HUD integration path has not been reverse-engineered.
- **DIM** (Driver Information Module) = the 12.3" digital driver display / instrument cluster. This is the heavily-worked feature in `the Android Auto+ app` (the "driver display" in commit messages) and in Aurora.

Key DIM architecture fact (from Aurora's ValentinJodo): the DIM map is **not drawn directly** — phone nav piggybacks on Volvo's **factory Navi** component via Sensus. Consequence: **DIM navigation requires Sensus Navigation to be activated in the car**; on cars without it, DIM nav does not work and is largely unexplored. For the OpenIHU/CarPlay side, "Phone maps on the DIM" is an OEM-style patch separate from the git repo and finicky per IHU generation.

See app-release-versioning, wireless-aa-plan.
