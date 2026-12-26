# dolphin-blood

The GameCube CPU core of Dolphin, ported to [Blood](https://github.com/anomalyco/blood) as an experiment:
interpreter, ARM64 JIT, and enough hardware to run simple homebrew in a window. GPL-2.0-or-later,
like Dolphin, whose instruction semantics it follows.

**It does not run games.** Missing: the GPU (CP/XF/BP/TEV), the audio DSP, discs, memory cards, Wii,
savestates, the MMU, and every setting and UI Dolphin has.

## Build and run

Needs Blood 0.0.23; the window also needs SDL3 from Homebrew.

    blood build gekko.main -o out/gekko            # headless
    blood build desktop.main -o out/dolphin-blood  # window
    out/dolphin-blood guest/pageflip.dol

    ANDROID_NDK_HOME=~/Library/Android/sdk/ndk/28.2.13676358 \
      blood build gekko.main --target android-arm64 -o out/gekko-android

## Checking the JIT

    out/gekko --lockstep 1500000 guest/hello.dol   # JIT against interpreter, block by block
    out/gekko --fuzz 100000 1 guest/hello.dol      # random programs, seed 1
    python3 guest/stamp.py out/gekko guest/bench.dol

Known differences from the interpreter, which Dolphin's ARM64 JIT shares: denormals stored by
`psq_st` are not flushed, denormal double multiplicands are rounded as normals, and NaN payloads differ.

## Layout

- `core/src/interp.blood`, `fp.blood`: interpreter and Gekko floating point
- `core/src/jit.blood`, `arm64.blood`: JIT and instruction encoders
- `core/src/hw.blood`: video timing, interrupts, controller, EXI; stubs for audio and disc
- `core/csrc/host.c`: executable memory and the guest address space
- `desktop/`: SDL3 window
- `guest/`: benchmark and homebrew
