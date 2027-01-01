# dolphin-blood

A port of [Dolphin](https://dolphin-emu.org)'s GameCube emulation to
[Blood](https://github.com/anomalyco/blood), for macOS and Android on ARM64. An experiment.
GPL-2.0-or-later, like Dolphin, whose code it is ported from.

**Two commercial games have been tried.** Metroid Prime boots, saves to a memory card and was
played on the Mac, with scripted buttons, through its first four rooms: shooting, locking on, missiles, scanning, doors, the map,
the Morph Ball and five minutes of random play, without a crash. Twilight Princess has only been run through its title sequence. Metroid Prime's disc reads match Dolphin's apart from menu movies it picks at random; its picture was compared
with Dolphin's only by eye.
Everything below was checked with homebrew and test programs, and with those two games.
It is not a complete port of Dolphin: Dolphin is about 500,000 lines and this is about 20,000.

## What works

| Part | State | Checked against Dolphin |
|---|---|---|
| CPU | interpreter and ARM64 JIT | interpreter: benchmark checksums; JIT against interpreter, block by block and with random programs |
| Graphics | software renderer on several threads | 12,498 of 12,500 image hashes from 2,500 random scenes are equal |
| Address translation and exceptions | BATs, page tables, DSI, ISI and the rest; `--mmu` turns on full translation, games known to need it get it by disc ID; stray accesses are logged and survived | 1,121 results: 1,083 (MMU off) and 1,074 (on) as Dolphin's interpreter, 30 differ from both of Dolphin's cores on purpose. No game that needs it has been run |
| Sound, high level (default) | AX, Zelda, ASnd, AESnd, memory card and GBA programs, as in Dolphin's HLE; unknown programs go to the interpreter | 560 checksums over 31 programs, no differences; three music players, same samples. Compared with Dolphin's HLE, not with a console |
| Sound, low level (`--dsp lle`) | DSP instruction interpreter | 60,000 random programs, no differences; three music players, same samples |
| Discs | ISO/GCM, CISO, GCZ, WIA, RVZ, also trimmed or purged; a second disc with `--disc2` | 349 results equal; 301 of 320 timings within 10 ticks; two discs: 355 equal |
| Start of a game, graphics FIFO timing | as Dolphin leaves and times them; `--language`, `--component` | 6 kinds of start, no differences; FIFO: 930 results equal |
| Settings for each game | made from Dolphin's own files: settings, patches and codes; `<game code>.ini` beside the saves wins over them. Not all settings have something to set yet | 2,179 games in 4 revisions read alike; 978 processor and 111 picture results. No game that needs one has been run |
| Cheats, saves | Action Replay and Gecko codes (`--cheats FILE.ini`), `.gci` import and export | codes: 780 results equal |
| Video, serial, expansion interfaces, memory cards | yes; a card can be a folder of `.gci` files, as in Dolphin | 879 of 882 results equal, the other three hash the time of day; folders: 486 results and 131 files equal |
| Controller ports | bongos, steering wheel, keyboard, dance mat, or a Game Boy Advance emulator over TCP | 260 results for each and 811 for the link, no differences; the link only with a scripted Game Boy |
| Card slots and serial ports | microphone, SDHC cards, Game Boy Advance cartridges, broadband adapter (stays on this computer unless given an address) | cartridge and adapter: 2,295 results equal, network on this computer only; microphone and SD cards have no Dolphin build to compare with |
| Save states | yes, own format | - |
| GPU renderer, Metal (the Mac app's default) | macOS on Apple GPUs, 1 to 4 times the resolution. `--renderer metal` is the exact one; `metal-fast` keeps framebuffer copies on the GPU and leaves texture filtering, moving and lighting vertices to it, in large batches. Without Metal the app falls back to `software` | 2,312 of 2,501 random scenes close to the software renderer, 14 differ for no known excuse; with vertices on the GPU 2,206 and 78, most of those where Dolphin's own GPU renderers differ from its software one too; Metroid Prime's first 7,500 fields |
| GPU renderer, Vulkan (the Android app's default) | Vulkan 1.1, written in Blood, including its SPIR-V compiler. `--renderer vulkan` and `vulkan-fast` in `gekko`; on a Mac that needs `brew install molten-vk vulkan-loader` | 14 of 2,501 random scenes differ for no known excuse when it can read the framebuffer, 59 on this Mac's driver, which lacks logic operations; with vertices on the GPU, as in `vulkan-fast`, 77 and 115; both games' openings on the Android emulator |
| GPU renderer, OpenGL | OpenGL and OpenGL ES, at 1 to 4 times the resolution. `--renderer gl` is the exact one, `gl-fast` keeps framebuffer copies and vertices on the GPU | 2,289 of 2,501 random scenes close to the software renderer, 27 differ for no known excuse; with vertices on the GPU 2,184 and 90; Metroid Prime to its first gameplay, at most 1.4% of pixels visibly off |
| Debugger | GDB's protocol for gdb and lldb, a prompt, breakpoints, watchpoints, symbols, memory search, block profile | text of all 65,536 DSP words as Dolphin writes it; the rest only against the interpreter, objdump and a program of our own |
| Netplay | two to four players on Macs and Android devices, exchanging only their controllers' buttons, as in Dolphin; with a protocol of its own, so never with Dolphin itself. See [Netplay](#netplay) | machines compared by hashes of every field: Metroid Prime and Twilight Princess over 9,000 fields with Metal, OpenGL, Vulkan and two resolutions, and 3,000 between the Mac's and Android's code; sessions on this computer only, over a line with delay, jitter and loss. Nobody has played on two real devices yet |
| Mac app | window, sound, four gamepads, keyboard, loading screen (`--no-splash` skips it) | - |
| Android app | touch controls, gamepads, sound, save states, GPU drawing, loading screen | on the emulator: Metroid Prime's opening; changing discs, cheats, settings, and moving saves with test discs; 16:9 with the widescreen hack in Twilight Princess, kept after a restart |

## What does not

- **Real phone GPUs**: neither Vulkan nor OpenGL ES has been confirmed on one yet, only on the emulator
- **Cheats**: switching one off doesn't undo what it already wrote to memory
- **Two-disc games**: only tried with test discs, not with a real game
- **Wii**: nothing at all; GameCube comes first
- **Devices on Android**: only a folder as a memory card has been tried there. They are set under Settings > Devices, except SD cards, cartridges and the broadband adapter's address: those go in `devices.txt`
- **Debugger**: no windows, and no breakpoints or stepping for the sound processor
- **Netplay between two real devices**: untried, and so is whether phones' GPUs keep in step with the others
- Dolphin's built-in Game Boy Advance, x86-64

## Speed

CPU time of all threads against Dolphin's C++ on an M1 Max, as fast as each can go, both drawing with Metal
(`metal-fast` at 1x here, one core for Dolphin), run by turns. The first row is from an older version of this port
on a busier Mac. Vulkan on a phone hasn't been measured.

| Part of the game | Dolphin | This port |
|---|---|---|
| Metroid Prime, logos and title, first 20 s (median of 5) | 3.3 s | 2.5 s |
| Metroid Prime, space cutscene, 50 s of 3D (median of 5) | 22.3 s | 17.6 s |
| Twilight Princess, opening ride, 50 s of 3D (median of 5) | 6.6 s | 6.7 s |

The first start of a game is slower than this: Metal has to compile programs the Mac hasn't seen, or has
forgotten. In Twilight Princess that is 4 to 7 s in all, which these numbers leave out as another process does it. The Mac app draws with
ubershaders meanwhile, so that it doesn't show as stutter. On Android that is a setting, off until it is tried on real devices.

Idle loops are skipped when one lap provably changes nothing. In 3D most of the time goes to the game's own translated code.

## Build

Needs [Blood](https://github.com/anomalyco/blood) 0.0.23. The Mac app needs SDL3 (`brew install sdl3`). The
Android app needs a JDK and the Android SDK with its build tools, platform 36 and NDK.

    ./build.sh          # out/gekko (command line) and out/desktop
    ./build.sh android  # out/gekko-android and out/dolphin-blood.apk
    ./build.sh all

## Run

    out/desktop [--renderer metal-fast|metal|gl-fast|gl|software] [--scale N] [--pal] [--threads N] [--saves DIR]
                [--language 0-5] [--component] [--dsp hle|lle] FILE
    out/gekko --game GZ2E01                   # the settings, patches and codes a game gets
    out/desktop --import-save FILE.gci --export-saves DIR   # moves saves, with or without a game

`--filter nearest|linear` forces how textures are filtered and `--anisotropy 2` to `16` keeps slanted ones sharp;
`--msaa 2`, `4` or `8` smooths edges with that many samples a pixel, or as many as the GPU has, and `--ssaa on` smooths
within textures too. All of these are for the fast renderers only. `--vertices cpu` keeps vertices off the GPU.

`--aspect 4:3|auto|16:9|stretch` sets the picture's shape. `--widescreen-hack on` shows more of the world in a wider one
instead of stretching it. It has the faults it has in Dolphin: things may be missing at the sides, and what a game draws
from a copy of its own picture is narrowed twice, such as the sun in Twilight Princess. The apps have both in their
graphics settings.

`--effect fxaa|tv|grey|sepia` changes the finished picture with one of Dolphin's shaders: smoother edges, an old television,
greys or browns. The graphics settings also have Dolphin's corrections of colours and gamma; on the command line these are
`--set Graphics.ColorCorrection.CorrectGamma=True` and so on. They work with every GPU renderer.

Sound goes through a port of Dolphin's mixer: when a game runs too slowly, short pieces are repeated instead of breaking up.
Volume, mute, pitch and how much is kept waiting are in the sound settings.

When a game needs a new shader, every GPU renderer can wait for it, use a slower general one (an ubershader), use the
general one until the special one is ready (the default on macOS), or skip the drawing. With antialiasing they always wait.
Shaders a game used before can be made during the loading screen. Vulkan's are kept between runs, and thrown away if they are
damaged or the driver changes.

Texture packs made for Dolphin work with every GPU renderer: PNG, and DDS with BC1, 2, 3 or 7. Put them in
`Load/Textures/<game code>` beside the saves, or on Android in `Android/data/org.dolphinblood/files/Load/Textures`, and they are
used from the next start of the game; the graphics settings can switch them off. What can't be read is named in the log. Another switch writes the game's own textures to
`Dump/Textures`, with Dolphin's names. In `gekko` it is `--textures DIR` and `--dump-textures DIR`.

`FILE` is a disc image or a DOL. Saves go to `~/.dolphin-blood`. F5 saves the state, F7 loads it, F9 resets,
F11 is fullscreen, Tab runs at full speed and Esc quits. F1, or a gamepad's back button, opens a menu
for changing the disc and for cheats: Action Replay and Gecko codes in `~/.dolphin-blood/<game code>.ini`. On Android, "Open a game" picks a file, and Select or Back opens the menu; a gamepad is enough for everything.

Controls, hotkeys and settings can be changed in both apps, for all games or for one. Holding Back on a gamepad makes its
other buttons hotkeys: R1 saves the state and L1 loads it, left and right change the slot, of which there are 10 with
pictures, R2 is fast forward and Start pauses.

## Netplay

Each player runs the whole game and sends only the buttons, so all need **the same version of this app and the same game**
(any format of image). On the Mac choose Netplay in the F1 menu, or start with `--host` or `--join ADDRESS`; on
Android there is Netplay above the list of games. The host says who has which port, sets the delay, for which the measured line
suggests a value, and starts. There is a chat, and a gamepad is enough for all of it.

**Reaching the host**: the others need its address, four numbers, and port 26403 over TCP. That works in the same network, with
a VPN such as Tailscale (whose address the host has to look up there), or if the host's router forwards the port. There are
no servers in between that would help. The port is open only from hosting until the game starts, but whoever reaches it then can join:
there is no password, and nothing is encrypted.

**The delay** is how many fields a button takes to count, for everybody. If the line is slower than that, the game waits. It
also waits for the slowest device, and while anybody has a menu open or the app in the background, however long that is; the host can send
them away. Whoever is not heard from for ten seconds is out: their
controllers are unplugged and the others play on. If the host leaves, everybody goes on alone.

**What the host decides** for all: clock, language, console settings, codes, sound mode and memory cards. All
play with copies of the host's cards, kept in `netplay/<game code>` beside the saves; nobody's own saves are written to, and only the host's are sent,
and the host's own don't get the progress either. The next session can go on with those copies. States, other
speeds, microphones and other devices, and changing discs are off.

**Staying in step**: the players' machines are compared all the time, and all are told in which field they
parted. They can't be the same in every case:

- The software renderer and the fast GPU renderers don't mix; joining is refused. The exact GPU renderers become fast ones.
- Different GPUs and resolutions go together because a game that asks the GPU (a pixel's colour or depth, how much was
  drawn) always gets the same made-up answer. Few games ask, but in those something may be missing. The host can let the game ask,
  which needs the same kind of GPU and the same resolution for all.
- Games that need copies of the picture in memory and look at them there part sooner or later on different GPUs. The host is
  warned of those that are known. Only the software renderer for everybody helps, and it is slow.

TCP was chosen over UDP because no field can run without everybody's buttons anyway, cards have to arrive whole, and
only the host needs an open port. The price is a short wait when a packet is lost, which a longer delay hides.

`gekko --netplay` plays without a window, for checks: run it alone for its options.

## Devices

`devices.txt` beside the saves says what is plugged in, one `name = value` a line: `port1` to `port4` (`pad`, `keyboard`,
`wheel`, `mat`, `bongos`, `gba`), `slot-a` and `slot-b` (`card`, `folder`, `mic`, `sd FILE`, `cartridge FILE`, `none`),
`serial1` (`network [ADDRESS]`) and `serial2` (`sd FILE`). It applies from the next start of a game.

Both apps write `log.txt` beside the saves: anything a game asked for that is missing, how fast it runs every
300 fields and, after a crash, where it was. On Android, "Share the log" sends it. **Please attach it when
reporting a game.**

`out/gekko` runs without a window; run it alone for its options.

## Debug

    out/gekko FILE --gdb 2345 [--symbols FILE]      # then in lldb: gdb-remote 2345, in gdb: target remote :2345
    out/desktop --gdb 2345 FILE                     # the same with a window; only this computer can connect
    out/gekko FILE --debug [--symbols FILE]         # a prompt instead; `help` lists its commands
    out/gekko FILE --fields 3000 --profile FILE     # which blocks ran how often and how long

The prompt's commands also work as `monitor ...` in gdb and `process plugin packet monitor ...` in lldb: disassembly of the
game's and the sound processor's code, the call stack, the console's threads, breakpoints that log or have conditions,
searching and dumping memory, registers of the devices and the graphics, save states. Symbols come from CodeWarrior's
and Dolphin's map files, ELF files, and Dolphin's signature files such as its `totaldb.dsy`, which isn't included. They are used in the log too.

Watchpoints make the game run in the interpreter while they are set. They see what the processor does, but not what devices and
the graphics chip write.

## Check

    guest/check.py

This runs the test programs and compares them with Dolphin's recorded output in `guest/ref`, so Dolphin
itself is not needed. The test disc and devkitPro's sample programs are not in the repository. The scripts in
`guest/` build them with Docker (`gxbuild.sh`, `discbuild.sh`); until then their checks cannot pass.

Known differences from the interpreter, which Dolphin's ARM64 JIT shares: denormals stored by `psq_st` are
not flushed, denormal double multiplicands are rounded as normals, and NaN payloads differ.

## Credits

Ported from [Dolphin](https://dolphin-emu.org) (GPL-2.0-or-later). `core/src/pgdata.blood` is made from its
`Data/Sys/GameSettings` by `guest/mkgames.py`, and `core/src/db_dspdata.blood` from its `DSPTables.cpp` by
`guest/mkdsp.py`. The debugger follows its `GDBStub.cpp`, `Expression.cpp` and `PPCSymbolDB.cpp`.

## Layout

- `core/src/`: the machine. `interp`, `fp`: interpreter; `jit`, `arm64`: translator; `gx`, `vertex`, `raster`,
  `texture`, `copy`, `pool`: graphics; `dsp`, `dsprom`, `audio`, `hle*`: sound; `blob`, `unpack`, `disc`, `boot`: discs;
  `vi`, `si`, `exi`, `hw`: devices; `np*`: netplay; `save`: save states; `log`: the log; `lockstep`, `fuzz`: self-checks;
  `db*`: the debugger
- `core/csrc/host.c`: memory, threads and files from the operating system
- `desktop/`: the Mac app (SDL3)
- `android/`: the Android app
- `guest/`: programs that run on the emulated console, and the checks
