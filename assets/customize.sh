# AROMA-Next Universal Root-App Launcher Bridge (Magisk v20-v31+ / KernelSU / APatch)
# Root Manager apps always execute install_module() -> customize.sh instead of update-binary.
# This bridge extracts and runs AROMA-Next's full Touch GUI (SurfaceControl + AudioTrack)
# and cleans up cleanly without leaving an empty ghost module behind.
SKIPUNZIP=1

BRIDGE_BASE="/data/local/tmp"
if [ ! -d "$BRIDGE_BASE" ] || [ ! -w "$BRIDGE_BASE" ]; then
  BRIDGE_BASE="${TMPDIR:-/dev/tmp}"
fi
BRIDGE_TMP="$BRIDGE_BASE/ani-bridge-$$"
rm -rf "$BRIDGE_TMP"
mkdir -p "$BRIDGE_TMP"
chcon u:object_r:system_file:s0 "$BRIDGE_TMP" 2>/dev/null || true

unzip -o "$ZIPFILE" "META-INF/com/google/android/update-binary" -d "$BRIDGE_TMP" >/dev/null 2>&1
if [ -f "$BRIDGE_TMP/META-INF/com/google/android/update-binary" ]; then
  chmod 755 "$BRIDGE_TMP/META-INF/com/google/android/update-binary"
  export BOOTMODE=true AROMA_PLAIN=1
  sh "$BRIDGE_TMP/META-INF/com/google/android/update-binary" 3 1 "$ZIPFILE"
  BRIDGE_RC=$?
else
  ui_print "! AROMA-Next bridge: update-binary not found in ZIP."
  BRIDGE_RC=1
fi

rm -rf "$BRIDGE_TMP" 2>/dev/null || true
# Self-clean launcher stub so no empty module remains in Magisk / KernelSU / APatch
[ -n "$MODPATH" ] && rm -rf "$MODPATH" 2>/dev/null || true
[ -n "$MODID" ] && rm -rf "/data/adb/modules/$MODID" "/data/adb/modules_update/$MODID" 2>/dev/null || true
[ -n "$TMPDIR" ] && [ "$TMPDIR" != "/" ] && rm -rf "$TMPDIR" 2>/dev/null || true

if [ "$BRIDGE_RC" -ne 0 ]; then
  abort "! AROMA-Next exited with status $BRIDGE_RC"
fi
ui_print "- AROMA-Next session finished cleanly."
exit 0
