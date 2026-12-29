# ihu-hud-framebuffer

*Scan-out/plane takeover of the IHU displays via DTD.dll (Renesas R-Car Display Unit) — DIM proven (AA+ plane.c); HUD has NO separate DU output (cluster-domain), so no simple local HUD framebuffer. Register model fully RE'd. PAUSED.*

Separate from the nav-glyph TBT path ([ihu-hud-tbt-path](ihu-hud-tbt-path.md)): the LOWER-LEVEL display-plane layer on IHU 3.2. **Status: RE'd to an authoritative picture 2026-12-27, then PAUSED at the user's request to focus on the nav-message path. Resume here when picking framebuffer work back up.**

The display controller is a **Renesas R-Car–class Display Unit (DU)** driven by **DTD.dll** (device `DTD1:`, version IOCTL 0x12090003 "11.103"); **GraphicsLib.dll** is the surface API (NPrimarySurface/NSurface/NSurfaceManager/NGFX_*). Modules analyzed: `DTD.dll-c270c2`, `GraphicsLib.dll` (imported + annotated + saved in the shared pyghidra project). Source: `platform\volvo_spa_plus\src\drivers\dtd\`. The "SGX" strings are the PowerVR GPU/2D engine (MMIO `0xE6EC0000`), NOT the scan-out — scan-out is the DU (`0xFEB00000`).

## Topology (HIGH confidence) — corrects the earlier "HUD = another display number" guess (WRONG)
The DU has **8 general planes (P1–P8)** (+ aux AP1/AP2) feeding **exactly 2 output channels** (two CRTCs — every timing reg exists in a plain + `…2`-suffixed pair: HDSR/HDSR2, VDER/VDER2, ESCR/ESCR2…). `DDI_Set_Display_Number` assigns each plane to channel **0 or 1 only** (GraphicsLib rejects any value ≠0/1). **There is NO third/"HUD" DU output.** In the main OS the 2 outputs are the center **CID (ch0)** and the **12.3" DIM (ch1)**, where AA+/`plane.c` already paints the live map. ⇒ **The windshield HUD is NOT a DU scan-out output; it is composited in the DIM/cluster domain.** Matches the on-car evidence in [ihu-hud-tbt-path](ihu-hud-tbt-path.md): the DIM 12.3" map is the local DU-ch1 plane (plane.c), while the HUD arrow rides DimManager→chart 0xA06→TCP 198.18.24.1:50000 to the **cluster ECU** (perturbing :50000 blanked the HUD arrow but left the DIM map rendering). The cluster ECU drives the HUD glass; its firmware is NOT in our dump.

## What this means for a CUSTOM image on the HUD
- **No simple local framebuffer poke reaches the HUD** (no HUD DU output to repoint). Pure arbitrary HUD pixels most likely need the cluster-ECU firmware we don't have.
- **Realistic lead = the DimManager chart-0xA06 feed to the cluster** (the nav-message path): a TbTArea `type=2 SetStringImage` item embeds a custom PNG the cluster could render — v0.3 on-car showed it did NOT render at itemID 2 (a text slot), but a HUD-specific itemID is untested. Ties into the nav-message work, not a DU poke. (`ThreeImagesArea` is NOT a bitmap channel — it's catalog IDs; see below.)
- **Route B (low confidence):** if the cluster happened to source the HUD from a region of the DU-ch1 feed, a generalized plane.c could paint it — but the on-car DIM-map-vs-HUD-arrow separation argues against it. Resolvable only by on-car surface enumeration.
- The "custom image on the HUD" the user saw another team show was therefore most plausibly cluster-side (chart 0xA06 image item, or a cluster-ECU hack), not a DU scan-out output.

## CONFIRMED mechanism + generalized register model (HIGH confidence; generalizes plane.c to all 8 planes)
`plane.c` (shipping) takes over the **DIM (DU ch1, plane 2)** by direct scan-out register control over `DTD1:`. Generalized:
- **IOCTLs (DTD_IOControl):** WRITE regs `0x80000008` (`DDI_Output_Reg`), READ reg `0x8000000c` (`DDI_Input_Reg`), `DDI_Get_Fb_Info` `0x80000058`, `DDI_Set_Display_Number` `0x80000090` (32B = 8×int 0/1, plane→channel), `DDI_SetPlainBuffMode` `0x80000080`, `SetDisplayOffset` `0x800000a0`, `GetHandle` `0x800000a8`, `Dsp_Lock/UnLock` `0x80000034/38`, Alpha lock/unlock, version `0x12090003`.
- **DDI_Output_Reg payload** = `[reg_count][(regNo,data,mask) × count]` (12B/triple, count 1..0x80) = plane.c's `write_both`.
- **Register index space** (683 logical regs → MMIO via table): `0x000–0x16F`→`0xE6EC0000` (sys/2D/SGX), **`0x170–0x297`→`0xFEB00000` (the DU)**, `0x298–0x2AA`→`0xFEB84000`.
- **Per-plane block** (confirmed twice — DTD `SetPlainBuffMode` + GraphicsLib `SetSurfaceInfo`): plane N (1-based) base = `(N-1)*0x18 + 0x197`, stride `0x18` (24 regs). Scan-out addrs `PnDSA0R=(N-1)*0x18+0x19E`, `DSA1R=+0x19F`, `DSA2R=+0x1A0`; `base+0` = mode/double-buffer (bit 0x30 set by SetPlainBuffMode; **bit 0x80 = flip-busy**). **Plane 2 → 0x1B6/0x1B7/0x1B8 = plane.c's FIRST/SECOND exactly.** Same block also has size `PnDSXR/PnDSYR`, on-screen pos `PnDPXR/PnDPYR`, stride `PnMWR`, src crop `PnSPXR/PnSPYR`, alpha `PnALPHAR`, format `PnMR`, transparent-color `PnTC1-3R`, byte-swap `PnSWAPR`. Z-order per channel: `0x27C` (ch0), **`0x27D` (ch1 = plane.c's ORDER)**, nibble-per-plane.
- **FB pool (DDI_Get_Fb_Info):** phys base `0x80100000`, size `0x04200000` (66 MB); planes packed, each `w*h*4*2` double-buffered BGRA.
- **GraphicsLib clean path:** `NPrimarySurface::Open(surfNo,0)` validates `surfNo<primary_cnt`, `GetSurfNoToPlainNo` maps surfNo→plane, fills w/h/plane. Surface table (`surf_data[i].{plain,width,height}`, `primary_cnt`, per-plane `DISPLAY` channel) lives in shared memory **`CLS_GRAPHICSHAREDMEMORY`**, boot-populated from variant config — **NOT static in the DLLs** ⇒ which plane/geometry maps to which display is runtime config, found only by on-car enumeration (`Open(surfNo,0)` for surfNo 0..primary_cnt-1).

## Safety (if ever poking the DU on-car)
`PnDSA*`/order regs are **live, shared** scan-out regs — a wrong plane index/channel corrupts the CID or the driving-relevant **DIM cluster**. Always read-save-restore (plane.c does), gate on flip-busy (`base+0 & 0x80`) + per-plane Dsp_Lock. NEVER touch the `…2`/timing regs or `DSYSR/DEFR` (reprogram physical panel timing → can blank a display).

## Ghidra saves (2026-12-27)
DTD.dll-c270c2: `DDI_Output_Reg_impl`@ef0521e8, `DDI_Input_Reg_impl`@ef053a58, `DTD_WriteOneReg_idx`@ef0510b8, `DDI_Set_Display_Number_impl`@ef051fa8, `DDI_SetPlainBuffMode_impl`@ef0545d0, `DDI_Get_Fb_Info_impl`@ef051820; plates on DTD_Init, SetPlainBuffMode, GraphicsLib `NGraphicsInitializer::SetSurfaceInfo`@41b3d63c. (DIMManager.exe untouched.)

## TbT nav-message route carries NO custom bitmap (fork RE, 2026-12-27)
None of the four `DimTbTCreatePicture` guide objects carries a bitmap: ManeuverIcon/LaneInfo = direction codes into built-in `.symb` glyphs; `TbTPic_ThreeImagesArea` = small integer **catalog IDs** (no w/h/stride/buffer/path; capture was count 2, IDs [6,12]); RoadNumberIcon/ExitNumberIcon = number **STRING + class/style** (not an image; populate path IS injectable — see [ihu-hud-tbt-path](ihu-hud-tbt-path.md)); TbTArea = text (settable content, fixed styling). So custom IMAGES are not in the TbT messages either.

Related: [ihu-hud-tbt-path](ihu-hud-tbt-path.md) (nav-glyph arrow/lane/text path — the active route), [hud-vs-driver-display](hud-vs-driver-display.md), [ihu-platform-stack](ihu-platform-stack.md).
