# To do

- Apps: change discs (`rt_disc_*`), language and component cable (`rt_set_*`), `.gci` saves (`rt_get_save`,
  `rt_add_save`), cheats (`rt_cheats_read` once, `rt_cheats_run` before every field).
- Renderers: act on `rt_game_flags`. `RT_MMU` in `retail.blood` repeats `MMU_GAMES` in `mmu.blood`; keep one list.
- Try with games: PAL60, progressive output, anything that needs the MMU, anything besides Metroid Prime.
- Each disc change leaks the old disc's mapping, about 16 MB for compressed images.
- A software hot reset stops the machine with a note; Dolphin only resets the drive.
- A disc read in progress when the lid opens fails; Dolphin completes it.
- Encrypted Action Replay codes. Gecko writes through a pointer into code already compiled may not take effect.
- F-Zero GX and PSO saves are tied to a card's serial number and not patched on import. Cards as `fd:N` don't work.
- Move what is left of `gl.c` to Blood.
