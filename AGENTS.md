# Working on dolphin-blood

Port what Dolphin does and check it against Dolphin; say plainly what is unchecked. Keep README.md true.

- `export PATH="$HOME/.blood/bin:$PATH"`. Build with `./build.sh [mac|android|all]`, never without LTO: std's
  `Ptr.read/write` are calls unless inlined. `blood check gekko.main` is quick. `guest/check.py` must pass.
- A worktree lacks the ignored test programs (`guest/*.dol`, `guest/disctest.iso`): copy them from the main checkout.
- Never commit games, keystores, or devkitPro's samples. Never use `rm -rf`; use `trash`.
- The Android signing key is `~/.android/dolphin-blood.keystore`. Another key would cost people their saves.
- Raise `versionCode` and `versionName` in `android/AndroidManifest.xml` for every APK that is given out, and `NP_VERSION` in
  `core/src/np_wire.blood` with it: netplay only lets the same version in.
- Whatever can make two players' machines differ (a setting, a clock, an answer from the GPU) has to go through `np_same.blood`.
- `note(c, KIND, a, b)` in `log.blood` records something missing or odd, once per value. Use it for every such case.

Blood 0.0.23, from experience:

- All files of a package share one namespace: top-level names must be unique across files, ignoring nothing.
  There are no imports. `let` is mutable. One statement per line.
- Arithmetic traps on overflow unless the function has `@overflow(wrap)`.
- Effects are declared with `needs { std.Unsafe, Host, Pool }` and given with `provide {..}` only in main and in
  `@c_fn`/`@export` functions. A new effect must be added to every caller's signature.
- `match` on integers takes `|` and guards but no ranges. `test` and `region` are keywords. Shift amounts of
  i32/i64 have the same type as the value. `[0u8; N]` needs a literal N; otherwise `Vec.filled(n, x)`.
- C sources are listed in `package.blood` under `c_sources`; `extern service` binds their functions.
- `blood profile gekko.main --release --lines -- ARGS`, and `blood build ... --fn X --asm`, show where time goes.

State lives in one block at `c.st`; offsets are constants such as `G_WORK + ...`. Anything there is in save
states: raise `SAVE_VERSION` when it changes, and list host addresses in `HOST_PARTS`.

Sound is high level unless `--dsp lle` is given. References made with the DSP interpreter need that option; `check.py` passes it by default. `guest/hlebuild.sh` builds the high-level sound tests.
- Start `out/desktop` in tests with `SDL_AUDIO_DRIVER=dummy`, or the owner hears every run.

`guest/speakers.py` checks the mixer without playing anything; `guest/mixer/build.sh` builds Dolphin's own to record its reference.
