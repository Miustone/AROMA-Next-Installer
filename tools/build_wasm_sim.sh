#!/usr/bin/env bash
# Build AROMA-Next-Installer WebAssembly Live Browser Simulator (Emscripten + SDL2 + Asyncify)
# Outputs: site/wasm/ani-sim.js + site/wasm/ani-sim.wasm + slim web demo ZIPs
set -euo pipefail

OUT_DIR="${1:-site/wasm}"
mkdir -p "$OUT_DIR"

VER="$(date +%y.%m)"
BLD="$(date +%Y.%m.%d)"

SRCS=(
  libs/zlib/adler32.c libs/zlib/compress.c libs/zlib/crc32.c libs/zlib/deflate.c
  libs/zlib/infback.c libs/zlib/inffast.c libs/zlib/inflate.c libs/zlib/inftrees.c
  libs/zlib/trees.c libs/zlib/uncompr.c libs/zlib/zutil.c
  libs/png/png.c libs/png/pngerror.c libs/png/pngget.c libs/png/pngmem.c
  libs/png/pngpread.c libs/png/pngread.c libs/png/pngrio.c libs/png/pngrtran.c
  libs/png/pngrutil.c libs/png/pngset.c libs/png/pngtrans.c libs/png/pngwio.c
  libs/png/pngwrite.c libs/png/pngwtran.c libs/png/pngwutil.c
  libs/minutf8/minutf8.c
  libs/minzip/DirUtil.c libs/minzip/Hash.c libs/minzip/Inlines.c
  libs/minzip/SysUtil.c libs/minzip/Zip.c
  libs/stb_vorbis/stb_vorbis.c
  libs/freetype/autofit/autofit.c libs/freetype/base/ftbase.c libs/freetype/base/ftbbox.c
  libs/freetype/base/ftbitmap.c libs/freetype/base/ftdebug.c libs/freetype/base/ftglyph.c
  libs/freetype/base/ftinit.c libs/freetype/base/ftmm.c libs/freetype/base/ftstroke.c
  libs/freetype/base/ftsynth.c libs/freetype/base/ftsystem.c libs/freetype/cff/cff.c
  libs/freetype/psaux/psaux.c libs/freetype/pshinter/pshinter.c libs/freetype/psnames/psnames.c
  libs/freetype/raster/raster.c libs/freetype/sfnt/sfnt.c libs/freetype/smooth/smooth.c
  libs/freetype/truetype/truetype.c
  src/edify/expr.c src/edify/parser.c
  src/controls/aroma_controls.c src/controls/aroma_dialogs.c src/controls/aroma_appearance_ui.c
  src/controls/aroma_control_button.c src/controls/aroma_control_check.c
  src/controls/aroma_control_checkbox.c src/controls/aroma_control_menubox.c
  src/controls/aroma_control_checkopt.c src/controls/aroma_control_optbox.c
  src/controls/aroma_control_textbox.c src/controls/aroma_control_threads.c
  src/controls/aroma_control_imgbutton.c src/controls/aroma_control_slider.c
  src/libs/ani_json.c src/libs/ani_wizard_eval.c src/libs/ani_preflight.c src/libs/ani_icons.c
  src/libs/aroma_array.c src/libs/aroma_audio.c src/libs/aroma_freetype.c
  src/libs/aroma_graph.c src/libs/graph_sdl.c
  src/libs/aroma_input.c src/libs/aroma_languages.c src/libs/aroma_libs.c
  src/libs/aroma_memory.c src/libs/aroma_png.c src/libs/aroma_zip.c
  src/ui/aui_theme.c src/ui/aui_props.c src/ui/aui_pages.c src/ui/aui_wizard.c
  src/anf/anf_fs.c src/anf/anf_rescue.c
  src/main/aroma_ui.c src/main/aroma_installer.c src/main/aroma_log.c
  src/main/aroma_settings.c src/main/aroma_net.c src/main/ani_online.c
  src/main/aroma_filemanager.c src/main/aroma_volkey.c src/main/aroma.c
)

echo "[ani-wasm] Compiling ${#SRCS[@]} C files to WebAssembly -> $OUT_DIR/ani-sim.js"
emcc -O2 -std=gnu11 -funsigned-char \
  -DANI_DESKTOP_SIM -D_AROMA_NODEBUG -DFT2_BUILD_LIBRARY=1 -DDARWIN_NO_CARBON -DPNG_ARM_NEON_OPT=0 \
  -DAROMA_NAME='"AROMA-Next-Installer"' \
  -DAROMA_VERSION="\"$VER\"" \
  -DAROMA_BUILD="\"$BLD\"" \
  -DAROMA_BUILD_CN='"NextGen-WASM"' \
  -Iinclude/wasm_shims -Iinclude -Isrc \
  -Wno-pointer-sign -Wno-incompatible-pointer-types -Wno-deprecated-declarations \
  -Wno-implicit-function-declaration -Wno-int-conversion \
  "${SRCS[@]}" \
  -sUSE_SDL=2 \
  -sASYNCIFY \
  -sASYNCIFY_STACK_SIZE=262144 \
  -sALLOW_MEMORY_GROWTH=1 \
  -sINITIAL_MEMORY=134217728 \
  -sSTACK_SIZE=4194304 \
  -sFORCE_FILESYSTEM=1 \
  -sMODULARIZE=1 \
  -sEXPORT_NAME=createAniSim \
  -sINVOKE_RUN=0 \
  -sEXIT_RUNTIME=0 \
  -sEXPORTED_RUNTIME_METHODS='["FS","callMain","ccall"]' \
  -sEXPORTED_FUNCTIONS='["_main","_ani_wasm_key","_ani_wasm_touch","_ani_wasm_save_shot"]' \
  -o "$OUT_DIR/ani-sim.js"

# Package slim web-only demo ZIPs (no arm64/arm32 binaries or busybox -> ~1.2 MB instant boot!)
rm -rf /tmp/ani_web_rec /tmp/ani_web_demo
mkdir -p /tmp/ani_web_rec /tmp/ani_web_demo
cp -r assets/* /tmp/ani_web_rec/
rm -rf /tmp/ani_web_rec/META-INF/com/google/android/aroma/sounds
(cd /tmp/ani_web_rec && zip -r9 -q - . ) > "$OUT_DIR/web-installer.zip"

cp -r /tmp/ani_web_rec/* /tmp/ani_web_demo/
cp -rf templates/demo/* /tmp/ani_web_demo/
(cd /tmp/ani_web_demo && zip -r9 -q - . ) > "$OUT_DIR/web-demo.zip"

rm -rf /tmp/ani_web_rec /tmp/ani_web_demo
ls -lh "$OUT_DIR"
