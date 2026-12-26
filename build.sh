#!/bin/sh
# Builds everything into out/. The optimisation levels were measured: std's memory reads are calls unless
# they are inlined across packages, and on Android only "full" does that. Usage: build.sh [mac|android|all]
set -e
cd "$(dirname "$0")"
SDK=${ANDROID_HOME:-$HOME/Library/Android/sdk}
export ANDROID_NDK_HOME=${ANDROID_NDK_HOME:-$(ls -d "$SDK"/ndk/* 2>/dev/null | sort -V | tail -1)}
case ${1:-mac} in mac|all)
  blood build gekko.main --release --lto thin -o out/gekko
  blood build desktop.main --release --lto thin -o out/desktop;; esac
case ${1:-mac} in android|all)
  blood build gekko.main --target android-arm64 --release --lto full -o out/gekko-android
  android/build.sh;; esac
