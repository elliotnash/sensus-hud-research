# Other people's parts

Most of this repository is its authors' own work: the research in [`docs/`](docs/),
and in [`tile/`](tile/) the HUD showcase probe (`probe/`), the QML (`qml/`), the
glyph generator (`tools/gen_glyphs.py`), the icons and the build. These parts are not:

| Part | From | Licence |
|---|---|---|
| `tile/sdk/` (start-up code, system library, build tools) | [OpenIHU SDK](https://github.com/x119/OpenIHU) by X119 | MIT |
| `tile/host/host.cpp`, `tile/host/qt51.h`, `tile/host/qt.imports`, `tile/host/rt64.c` (the Qt 5.1 tile host) | [aaayd/sensus-apps](https://github.com/aaayd/sensus-apps) `stopwatch-tile` | MIT |
| `tile/tools/ihu-manifest.py`, `tile/tools/deploy-vbf.py` (packaging; the VBF layout is madboydwg's [vbf-usb-pack](https://github.com/madboydwg/vbf-usb-pack)) | [SPAppstore](https://github.com/aaayd/SPAppstore) by aaayd | MIT |

Everything above is MIT-licensed; their notices are preserved in the files and in
`tile/sdk/LICENSE`. The project's own code is MIT too (see [`LICENSE`](LICENSE)).

## Note on the reverse engineering

The addresses, offsets and field layouts in `docs/` were recovered from one specific
IHU 3.2 firmware build. **Function names are the authors' own labels**, assigned during
analysis; an independent reverse engineer may name the same functions differently. Treat
the names as a guide and the addresses/offsets as the ground truth for that build.
