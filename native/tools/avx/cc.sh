#!/usr/bin/env bash
# AVX quick compile check (wasm flags of build.sh) of src/sys/avx/*.cpp or the files given; objects -> build/out_avx/cc
export MSYS_NO_PATHCONV=1
N="$(cygpath -m "$(cd "$(dirname "$0")/../.." && pwd)")"
SDK="C:/MSFS 2024 SDK"; CLANG="$SDK/WASM/llvm/bin/clang-cl.exe"; SYS="$SDK/WASM/wasi-sysroot"
FLAGS=(/nologo /O2 /GS- --target=wasm32-unknown-wasi "/clang:--sysroot=$SYS" /clang:-fno-exceptions /clang:-fms-extensions
  -Werror=return-type -Wno-unused-command-line-argument /W3 /D_MSFS_WASM /D__wasi__
  "/I$SYS/include" "/I$SYS/include/c++/v1" "/I$SDK/WASM/include" "/I$N/src" /D_LIBCPP_HAS_NO_THREADS /TP /std:c++20 /Zc:__cplusplus)
mkdir -p "$N/build/out_avx/cc"
files=("$@"); [ ${#files[@]} = 0 ] && files=($(cd "$N" && ls src/sys/avx/*.cpp))
rc=0
for s in "${files[@]}"; do
  "$CLANG" "${FLAGS[@]}" /c "$N/$s" "/Fo$N/build/out_avx/cc/$(basename "$s" .cpp).o" 2>&1 | grep -v "^$" | head -40 || true
  [ -f "$N/build/out_avx/cc/$(basename "$s" .cpp).o" ] || rc=1
done
exit $rc
