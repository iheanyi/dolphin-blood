# To do

- Android still waits for new shaders. In Metroid Prime that freezes the first Morph Ball for 6 s on a Mac with nothing kept (211 programs, 29 s
  in the ten seconds around it), against none with "Use a general one meanwhile". Make that Android's default once it was tried on a real device.
- Try with games: PAL60, progressive output, anything that needs the MMU, anything besides Metroid Prime and Twilight Princess's title.
- Devices (`core/src/pe*.blood`): Dolphin's built-in Game Boy Advance, the triforce baseboard, the modem, the memory
  card slot's AD16, standard capacity SD cards. Save states don't hold what is on folders, cartridges and SD cards.
- The Devices screen on Android has no SD cards and cartridges, which need a file that can be written to and found again
  (a copy in `saves`, or `fd:N`). Neither app's screen takes an address for the broadband adapter: that goes in `devices.txt`.
- Debugger (`core/src/db*.blood`): breakpoints and stepping for the sound processor, the console's threads as gdb's threads,
  Dolphin's branch watch and code difference tools, FIFO recordings, and windows for any of it. `n` and `out` count calls
  and returns, so a switch of threads on the way confuses them. `core/src/db_dspdata.blood` is made from Dolphin's DSPTables.cpp.
- `out/desktop --shot` crashes with Metal if the program never drew anything.
- Vertices on the GPU: 17 scenes of `gxtest` with triangles crossing the near or far plane differ from the software renderer, mostly in depth, for a reason not found: 65, 685, 964, 1076, 1126, 1256, 1368, 1470, 1636, 1648, 1689, 1709, 1788, 2116, 2339, 2410, 2480 on Metal; on OpenGL 2198 and not 1689. Where they are far apart (964, 1648, 1709, parts of 1368 and 1636) Dolphin's Metal renderer mostly has ours. Elsewhere it is a few hundred of 16.7 million steps, and Dolphin's Metal is itself thousands off its software renderer there, so it can't tell.
- Apple's OpenGL with vertices on the CPU: wrong depths at triangles' edges, in blocks of 2x2 pixels, in scenes 311, 359, 494, 523, 1008, 1263, 1439, 1832 and 2154 of `gxtest`. Metal has them right.
- Decoding textures on the GPU isn't worth it in the two games tried: Metroid Prime decodes 181 images in 3,000 fields of its heavy scene, Twilight Princess 113 in its first 4,500. Reopen if a game decodes many more.
- Hashing textures takes about 3% of the main thread in that scene. Looking at 128 samples of each, Dolphin's default, saved 3.5% of the instructions, but can miss changes: only for the fast renderers, and only once games can ask for more.
- Texture packs: Dolphin's warnings about pictures of another shape or an uneven scale are missing, and so are its graphics mods and packs in its resource pack format (`.zip`). The software renderer doesn't use them.
- Colour space correction (`tint` in `core/src/glpost.blood`) does what Dolphin does, but Dolphin seems to apply its matrices transposed: the written American and European rows add up to 1, which would keep white white, yet American white becomes (250, 255, 255). Ask Dolphin's developers, and change both or neither.
- Netplay (`core/src/np*.blood`): servers that help to reach the host (Dolphin's traversal and relay), finding hosts in the same
  network, names instead of numbers and IPv6 for addresses, a password; golf mode (the delay follows whoever plays);
  rollback; sending buttons over UDP with those of the last fields, so that a lost packet costs nothing; changing discs;
  taking the host's cards back into the host's own saves; choosing another port's kind of controller. Try it on real devices,
  above all Android ones with Vulkan next to a Mac.
