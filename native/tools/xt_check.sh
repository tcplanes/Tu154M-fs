#!/usr/bin/env bash
# XTLUA stream: compile src/sys/xt + src/sys/clicks with the SDK clang-cl and the build.sh flags (syntax + codegen,
# no link), so the stream can check its own files while sibling streams have work in progress.
#   bash native/tools/xt_check.sh [file.cpp ...]
export MSYS_NO_PATHCONV=1
N="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
SDK="${MSFS2024_SDK:-C:/MSFS 2024 SDK}"; SDK="${SDK%/}"
CLANG="$SDK/WASM/llvm/bin/clang-cl.exe"; SYS="$SDK/WASM/wasi-sysroot"
FLAGS=(/nologo /O2 /GS- --target=wasm32-unknown-wasi "/clang:--sysroot=$SYS" /clang:-fno-exceptions /clang:-fms-extensions
  -Werror=return-type -Wno-unused-command-line-argument -W3 /D_MSFS_WASM /D__wasi__ "/I$SYS/include" "/I$SYS/include/c++/v1"
  "/I$SDK/WASM/include" "/I$N/src" /D_LIBCPP_HAS_NO_THREADS /TP /std:c++20 /Zc:__cplusplus)
OD="$N/build/out_xtlua/check"; mkdir -p "$OD"
if [ $# -gt 0 ]; then SRC="$*"; else SRC=$(cd "$N" && ls src/sys/xt/*.cpp src/sys/clicks/*.cpp); fi
fail=0; pids=()
for s in $SRC; do
  "$CLANG" "${FLAGS[@]}" /c "$N/$s" "/Fo$OD/$(basename "$s" .cpp).o" & pids+=($!)
done
for p in "${pids[@]}"; do wait "$p" || fail=1; done
[ $fail = 0 ] && echo "xt_check OK" || { echo "xt_check FAILED"; exit 1; }
