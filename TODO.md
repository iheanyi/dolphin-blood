# To do

- Renderers: act on `rt_game_flags`.
- Try with games: PAL60, progressive output, anything that needs the MMU, anything besides Metroid Prime and Twilight Princess's title.
- Devices (`core/src/pe*.blood`): Dolphin's built-in Game Boy Advance, the triforce baseboard, the modem, the memory
  card slot's AD16, standard capacity SD cards. Save states don't hold what is on folders, cartridges and SD cards.
- The Devices screen on Android has no SD cards and cartridges, which need a file that can be written to and found again
  (a copy in `saves`, or `fd:N`). Neither app's screen takes an address for the broadband adapter: that goes in `devices.txt`.
- `out/desktop --shot` crashes with Metal if the program never drew anything.
