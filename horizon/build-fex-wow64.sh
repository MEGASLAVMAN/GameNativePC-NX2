#!/bin/bash
# FEX DLLs and the 32-bit (WoW64) Wine DLLs, then the SD card layout.
# Run inside the steamgrator-switch-pe container, from the repository root, after the build steps in
# horizon/README.md (fetch.py done, tools configured, wine.nro built):
#   bash horizon/build-fex-wow64.sh
set -e
cd "$(dirname "$0")/.."
source "$DEVKITPRO/switch2vars.sh"
unset CC CXX CFLAGS CXXFLAGS CPPFLAGS LDFLAGS LIBS AR RANLIB STRIP
S=$PWD/horizon/fex/src

# libarm64ecfex.dll runs 64-bit x86 programs, libwow64fex.dll runs 32-bit ones
for pair in arm64ec:arm64ec-w64-mingw32 wow64:aarch64-w64-mingw32; do
    B=$PWD/horizon/build/fex-${pair%:*}
    cmake -S "$S" -B "$B" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$S/Data/CMake/toolchain_mingw.cmake" \
        -DMINGW_TRIPLE="${pair#*:}" -DCMAKE_BUILD_TYPE=Release -DENABLE_LTO=False -DBUILD_TESTING=False \
        -DFEX_PHYSICAL_COUNTER=TRUE -DCMAKE_C_FLAGS=-DRPMALLOC_SMALL_SPANS
    ninja -C "$B" -j"${JOBS:-4}"
done

source "$DEVKITPRO/switch2vars.sh"
export JOBS=${JOBS:-4}
# Wine DLLs with i386 support, in a separate tree (pe-wow)
export PEOBJ=pe-wow PEARCHS=i386,arm64ec,aarch64
horizon/build.sh peconfigure pe sd
