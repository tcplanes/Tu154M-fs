#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"           # Documents/Tu154M_MSFS
DOCS="$(cd "$ROOT/.." && pwd)"
SIM2020=""; [ "${1:-}" = "--2020" ] && SIM2020=1
if [ -n "$SIM2020" ]; then
  SRC_PKG="${T154N_SRC_PKG:-$ROOT/project2020/Packages/tu154m-fs}"
  OUT="$DOCS/Tu154M_MSFS_native/Packages2020/tu154m-fs-native"
  SPB="${T154N_SPB:-$DOCS/Tu154M_MSFS_native/menu_project2020/Packages/tu154n-menu/InGamePanels/t154n-menu.spb}"
  TAG=native2020
else
  SRC_PKG="${T154N_SRC_PKG:-$DOCS/Tu154M_release/zip_RC-24-MSFS2024/Community/tu154m-fs}"
  OUT="$DOCS/Tu154M_MSFS_native/Packages/tu154m-fs-native"
  SPB="${T154N_SPB:-$DOCS/Tu154M_MSFS_native/menu_project/Packages/tu154n-menu/InGamePanels/t154n-menu.spb}"
  TAG=native
fi
WASM="$ROOT/native/build/out_$TAG/tu154_native.wasm"
COMMUNITY="$APPDATA/Microsoft Flight Simulator 2024/Packages/Community/tu154m-fs-native"

LOG="$ROOT/native/build/out_${TAG}_log.txt"
rm -f "$WASM"
set +e
(cd "$ROOT/native" && T154_SIM2020="$SIM2020" NATIVE_TAG=$TAG NATIVE_DEFS=/DT154_NATIVE_PKG bash build/build.sh) > "$LOG" 2>&1
rc=$?
set -e
grep -E "PASS|FAIL| error" "$LOG" || true
if [ $rc -ne 0 ] || grep -q -E " error|FAIL" "$LOG" || ! grep -q "IMPORT CHECK PASS" "$LOG" || ! grep -q "MSFS CHECK PASS" "$LOG"; then
  echo "BUILD FAILED (exit $rc) - nothing packaged or installed, see $LOG"; exit 1
fi
[ -f "$WASM" ] || { echo "no wasm"; exit 1; }
[ -z "$SIM2020" ] && [ -f "$ROOT/native/build/smoke_nav.js" ] && node "$ROOT/native/build/smoke_nav.js" "$WASM" 1500 | tail -4   # smoke host = MSFS 2024 imports only
node "$ROOT/tools/native/native_pkg.js" "$SRC_PKG" "$OUT" "$WASM" "$SPB"

if [ "${1:-}" = "--install" ]; then
  if tasklist | grep -qi -E "flightsimulator2024|fspackagetool"; then echo "MSFS / fspackagetool running: not installing (staged in $OUT)"; exit 2; fi
  robocopy "$(cygpath -w "$OUT")" "$(cygpath -w "$COMMUNITY")" //MIR //NFL //NDL //NJH //NP | grep -E "Files|Ended" || true
fi
