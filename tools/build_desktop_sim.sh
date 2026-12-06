#!/usr/bin/env bash
# Build AROMA-Next-Installer Native PC Desktop Simulator (SDL2 + Headless PNG Capture)
# Requirements on Ubuntu/Debian: sudo apt-get install -y gcc pkg-config libsdl2-dev
set -euo pipefail

OUT="${1:-out/bin/ani-sim-linux-x86_64}"
mkdir -p "$(dirname "$OUT")"

SDL_CFLAGS="$(pkg-config --cflags sdl2)"
SDL_LIBS="$(pkg-config --libs sdl2)"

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
  src/libs/aroma_graph.c src/libs/graph_android.c src/libs/graph_drm.c src/libs/graph_sdl.c
  src/libs/aroma_input.c src/libs/aroma_languages.c src/libs/aroma_libs.c
  src/libs/aroma_memory.c src/libs/aroma_png.c src/libs/aroma_zip.c
  src/ui/aui_theme.c src/ui/aui_props.c src/ui/aui_pages.c src/ui/aui_wizard.c
  src/anf/anf_fs.c src/anf/anf_rescue.c
  src/main/aroma_ui.c src/main/aroma_installer.c src/main/aroma_log.c
  src/main/aroma_settings.c src/main/aroma_net.c src/main/ani_online.c
  src/main/aroma_filemanager.c src/main/aroma_volkey.c src/main/aroma.c
)

echo "[ani-sim] Compiling ${#SRCS[@]} translation units -> $OUT"
gcc -O2 -std=gnu11 -funsigned-char \
  -DANI_DESKTOP_SIM -D_AROMA_NODEBUG -DFT2_BUILD_LIBRARY=1 -DDARWIN_NO_CARBON -DPNG_ARM_NEON_OPT=0 \
  -DAROMA_NAME='"AROMA-Next-Installer"' \
  -DAROMA_VERSION="\"$VER\"" \
  -DAROMA_BUILD="\"$BLD\"" \
  -DAROMA_BUILD_CN='"NextGen-Sim"' \
  -Iinclude -Isrc $SDL_CFLAGS \
  -Wno-pointer-sign -Wno-incompatible-pointer-types -Wno-deprecated-declarations \
  "${SRCS[@]}" \
  $SDL_LIBS -lpthread -lm \
  -o "$OUT"

strip "$OUT" 2>/dev/null || true
ls -lh "$OUT"
