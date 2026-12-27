# To do

- Renderers: act on `rt_game_flags`.
- Try with games: PAL60, progressive output, anything that needs the MMU, anything besides Metroid Prime and Twilight Princess's title.
- A software hot reset stops the machine with a note; Dolphin only resets the drive.
- A disc read in progress when the lid opens fails; Dolphin completes it.
- Encrypted Action Replay codes. Gecko writes through a pointer into code already compiled may not take effect.
- F-Zero GX and PSO saves are tied to a card's serial number and not patched on import. Cards as `fd:N` don't work.
- Vertices on the GPU: 17 scenes of `gxtest` with triangles crossing the near or far plane differ from the software renderer, mostly in depth, for a reason not found: 65, 685, 964, 1076, 1126, 1256, 1368, 1470, 1636, 1648, 1689, 1709, 1788, 2116, 2339, 2410, 2480 on Metal; on OpenGL 2198 and not 1689. Where they are far apart (964, 1648, 1709, parts of 1368 and 1636) Dolphin's Metal renderer mostly has ours. Elsewhere it is a few hundred of 16.7 million steps, and Dolphin's Metal is itself thousands off its software renderer there, so it can't tell.
- Apple's OpenGL with vertices on the CPU: wrong depths at triangles' edges, in blocks of 2x2 pixels, in scenes 311, 359, 494, 523, 1008, 1263, 1439, 1832 and 2154 of `gxtest`. Metal has them right.
