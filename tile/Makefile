# IHU HUD Showcase - a windshield HUD glyph-cycle tile for Homebrew (SPAppstore) on the Volvo SPA IHU 3.2.
#
#   make            build build/pkg (the app folder: exe, qml, icons, manifest)
#   make vbf        build/vbf/<app>_v<ver>.vbf  (install with Homebrew > Repositories > Install from USB)
#   make glyphs     regenerate probe/glyph_table.h + qml/glyphs.js.inc from tools/gen_glyphs.py
#   make icons      redraw icons/*.png (needs pillow; run once, committed thereafter)
#   make clean
#
# Self-contained: it uses only the vendored sdk/ (OpenIHU SDK, MIT) and tools/. Targets the Cortex-A15
# of the IHU 3.2 (this is a 3.2 tool); it is not built for the 3.0's A9.
SDK     := sdk
PY      := python3
CC      := clang
LD      := lld-link
EXE     := build/ihuhud.exe
PKG     := build/pkg
VER     := $(shell sed -n 's/^VersionName *= *\([^ ;]*\).*/\1/p' app.conf)

CFLAGS  := --target=thumbv7-pc-windows-msvc -mcpu=cortex-a15 -mthumb -mfpu=vfpv4-d16 \
  -mno-unaligned-access -fno-vectorize -fno-slp-vectorize -mno-movt -O2 -ffreestanding -fno-builtin \
  -fno-stack-protector -mno-stack-arg-probe -fshort-wchar -Wall -Wno-unused-function \
  -I$(SDK)/include -Iprobe -Ibuild/inc

OBJ := $(addprefix build/,host.o probe.o util.o rt64.o crt0.o ihulib.o entry.o)
QTLIB  := build/lib/libihu_qt.a build/lib/Qt5Core.lib build/lib/Qt5Gui.lib build/lib/Qt5Quick.lib
XLIB   := build/lib/libihu_coredll_x.a build/lib/coredll_x.lib
BASELIB:= $(SDK)/lib/libihu_coredll.a $(SDK)/lib/coredll.lib

.DEFAULT_GOAL := pkg

# The vendored SDK generates its import stub libs + headers from spec/ on first build (they are not
# committed - see .gitignore). coredll.lib stands in for all of them.
$(SDK)/lib/coredll.lib:
	$(MAKE) -C $(SDK) libs

# generated base imports header (and libs) the SDK headers include
$(SDK)/include/ihu/imports_coredll.h: $(SDK)/lib/coredll.lib

build:
	mkdir -p build build/inc build/lib

# extra coredll imports the probe needs (storage + registry enum), on top of the SDK's coredll
build/inc/imports_coredll_x.h build/lib/coredll_x.lib: probe/spec/coredll_x.spec | build
	$(PY) $(SDK)/tools/ihu-genimports.py $< --inc build/inc --lib build/lib --tmp build/tmp

# Qt 5.1 imports the host uses
build/lib/libihu_qt.a: host/qt.imports | build
	$(PY) $(SDK)/tools/ihu-cxximports.py $< --lib build/lib --tmp build/tmp

build/host.o: host/host.cpp host/qt51.h probe/probe.h build/inc/imports_coredll_x.h $(SDK)/include/ihu/imports_coredll.h | build
	clang++ $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -c $< -o $@
build/probe.o: probe/probe.c probe/probe.h probe/util.h probe/ce_storage.h probe/glyph_table.h build/inc/imports_coredll_x.h $(SDK)/include/ihu/imports_coredll.h | build
	$(CC) $(CFLAGS) -c $< -o $@
build/util.o: probe/util.c probe/util.h probe/ce_storage.h build/inc/imports_coredll_x.h $(SDK)/include/ihu/imports_coredll.h | build
	$(CC) $(CFLAGS) -c $< -o $@
build/rt64.o: host/rt64.c | build
	$(CC) $(CFLAGS) -c $< -o $@
build/crt0.o: $(SDK)/crt/crt0.c | build
	$(CC) $(CFLAGS) -c $< -o $@
build/ihulib.o: $(SDK)/crt/ihulib.c | build
	$(CC) $(CFLAGS) -c $< -o $@
build/entry.o: $(SDK)/crt/entry.s | build
	$(CC) --target=thumbv7-pc-windows-msvc -c $< -o $@

$(EXE): $(OBJ) $(QTLIB) $(XLIB) $(SDK)/lib/coredll.lib
	$(LD) /machine:arm /filealign:0x1000 /subsystem:windows /entry:ihu_arm_entry /nodefaultlib /base:0x10000 /Brepro \
	  /merge:.rdata=.data /out:$@ $(OBJ) $(QTLIB) $(XLIB) $(BASELIB)
	$(PY) $(SDK)/tools/ihu-cefix.py $@
	$(PY) $(SDK)/tools/ihu-check.py $@

pkg: $(EXE) icons/app_pane.png icons/icon.png icons/mini.png icons/tile.png qml/main.qml qml/Button.qml app.conf LICENSE
	rm -rf $(PKG) && mkdir -p $(PKG)/qml
	cp $(EXE) $(PKG)/ihuhud.exe
	cp icons/app_pane.png icons/icon.png icons/mini.png icons/tile.png LICENSE $(PKG)/
	cp qml/main.qml qml/Button.qml $(PKG)/qml/
	$(PY) tools/ihu-manifest.py app.conf $(PKG)
	@echo "package ready: $(PKG)"

vbf: pkg
	mkdir -p build/vbf
	$(PY) tools/deploy-vbf.py pack $(PKG) build/vbf --app-version $(VER) --sw-version AA
	@ls -l build/vbf

glyphs:
	$(PY) tools/gen_glyphs.py

icons:
	cd icons && (python3 -c "import PIL" 2>/dev/null && python3 make-icons.py || uv run --no-project --with pillow python3 make-icons.py)

clean:
	rm -rf build

.PHONY: pkg vbf glyphs icons clean
