#!/bin/sh
# Builds Dolphin's mixer as a program: build.sh DOLPHIN_SOURCE OUTPUT. `guest/speakers.py --record OUTPUT` then runs it.
# No fused multiplications, which a compiler may choose or not: only so are results the same everywhere.
set -e
here=$(cd "$(dirname "$0")" && pwd)
stub=$(mktemp -d)
for h in AudioCommon/SurroundDecoder.h AudioCommon/WaveFile.h AudioCommon/Enums.h Common/Assert.h Common/ChunkFile.h Common/Config/Config.h \
  Common/Logging/Log.h Core/Config/MainSettings.h Core/Core.h Core/System.h; do
  mkdir -p "$stub/$(dirname $h)"
  echo '#include "stubs.h"' > "$stub/$h"
done
c++ -std=c++20 -O2 -ffp-contract=off -I"$stub" -I"$here" -I"$1/Source/Core" -I"$1/Externals/fmt/fmt/include" \
  "$here/mixer.cpp" "$1/Source/Core/AudioCommon/Mixer.cpp" -o "$2"
