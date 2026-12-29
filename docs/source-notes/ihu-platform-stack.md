# ihu-platform-stack

*What the Sensus IHU 3.2 runs under the hood - supplier platform, frameworks, and where the extracted firmware/modules live for Ghidra*

The Sensus IHU 3.2 (SPAPlus 09.5x, 2019 XC60) is a **Mitsubishi Electric "VICTORIA4"** platform on WinCE 7 ARM. Fingerprints: registry `HKCU\Software\MITSUBISHI\VICTORIA4\...`, the "N" app framework (`NStandardLib.dll`: NThread/NString/NSyncObject/NLogFile), and Melco codecs (`MelcoDecoder/Encoder_ARM.dll`). Build paths in binaries: `C:\SPAIHU\M-CPU\...`.

Extracted firmware for RE (all WinCE7 ARM PE32, import to Ghidra as `ARM:LE:32:v8` / `windows`):
- **Main M-CPU OS modules** (full set, 557): `../../ihu-emmc-carve/extracted-modules/C_main-os/` (and `D_main-os`, the A/B copy). Carved from the eMMC dump. Holds HMIManager.exe, the BT stack (btapi4.dll, xBtProt.dll), IPILib.dll, RNCommLib.dll, ws2.dll, dhcpsrv.dll, aoap.dll, etc.
- **Projection apps** (the car's own Android Auto + CarPlay): `../../firmware/extracted/32343706/projection/` = `AndroidAuto.exe`, `AndroidAutoAdapter.dll` (Google AAP receiver library, "<AAP_RCVLIB>"), `DiPO.exe`/`DipoClient.dll` (CarPlay). Same files also at eMMC `\SD2\APL` (mnt/p2/APL).

The car's own Android Auto **contains** the full Google wireless-setup receiver code but at runtime the stock 3.2 AA is **USB/AOAP only** (aoap.dll). See aa-wireless-setup-protocol, ihu-bluetooth-api, ihu-wifi-topology.
