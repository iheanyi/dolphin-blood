# To do

- Apps: change discs (`rt_disc_*`), language and component cable (`rt_set_*`), `.gci` saves (`rt_get_save`,
  `rt_add_save`), cheats (`rt_cheats_read` once, `rt_cheats_run` before every field).
- Renderers: act on `rt_game_flags`. `RT_MMU` in `retail.blood` repeats `MMU_GAMES` in `mmu.blood`; keep one list.
- Try with games: PAL60, progressive output, anything that needs the MMU, anything besides Metroid Prime.
- Each disc change leaks the old disc's mapping, about 16 MB for compressed images.
- Devices (`core/src/pe*.blood`): Dolphin's built-in Game Boy Advance, the triforce baseboard, the modem, the memory
  card slot's AD16, standard capacity SD cards. Save states don't hold what is on folders, cartridges and SD cards.
- `out/desktop --shot` crashes with Metal if the program never drew anything.
