#!/bin/sh
# builds build/gba/libmgbashim.so against the headless mGBA in build/mgba (see README)
set -e
WT=$(cd "$(dirname "$0")/../../../.." && pwd)
M=/bigdata/agent-tom/projects/fsadecomp/dolphin/Externals/mGBA/mgba
DEFS=$(grep -o "\-D[A-Z_0-9]*\b" "$WT/build/mgba/CMakeFiles/mgba.dir/flags.make" | grep -v "mgba_EXPORTS\|_7ZIP\|LUA_VERSION" | sort -u | tr '\n' ' ')
gcc -O2 -shared -fPIC $DEFS -o "$WT/build/gba/libmgbashim.so.new" "$WT/gba/client/tools/harness/mgbashim.c" \
    -I"$WT/build/mgba/include" -I$M/include -L"$WT/build/mgba" -lmgba -Wl,-rpath,"$WT/build/mgba"
# replace atomically: harness runs that have the old one loaded keep it
mv -f "$WT/build/gba/libmgbashim.so.new" "$WT/build/gba/libmgbashim.so"
