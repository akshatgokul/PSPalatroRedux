# Known issues

Where PSPalatroRedux differs from Balatro, and what is not done yet. Anything not
listed here aims to match the game and the
[Balatro Wiki](https://balatrowiki.org/).

## Game rules

- **Version.** Rules and values follow the wiki for Update 1.0.1f. The
  updates after 1.0.1f added face card packs (Friends of Jimbo, not in this
  port) and an option to show stake stickers on jokers, which is not in this
  port either. The `Balatro.exe` the game reads its assets from is v1.0.0n,
  so art added in newer builds is missing (see Rendering).
- **Shortcut** skips each isolated missing rank. Two missing ranks in a row
  break the run, as in the game.
- **Straights** need 5 distinct ranks (4 with Four Fingers).
- **To the Moon** raises the interest rate by $1 per copy and pays through the
  Interest row.
- **Rocket** starts at $1 and gains $2 per Boss Blind defeated.
- **Seeds** give the draws of v1.0.0n, so what decides a draw follows that
  version instead: joker rarities, 8 Ball (two or more played 8s make a
  Planet), Gros Michel (1 in 4), Bloodstone (1 in 3 for X2), Vagabond ($3 or
  less), Madness (every Blind), To Do List (new hand after a payout) and the
  Gold Stake (-1 hand size). Prices, Perishable and Rental stay 1.0.1f.
- **Seed differences left.** Opening the collection does not roll To Do List
  hands. With every voucher owned the shop offers none, where the game offers
  Blank again.
- **Magician** enhances 2 cards.
- **"Up to N" Tarots** (Empress, Hierophant, Strength, Hanged Man, Star, Moon,
  Sun, World) accept 1 to N selected cards.
- **Score display** shows comma-grouped integers below 1e11 and `1.23e12`
  style above. X-mult popups use `%g`.
- **Ante 39 and later** (on all three scalings) have their blind score capped
  at `DBL_MAX`. Chips times Mult saturates to infinity past about 1.8e308,
  which always beats the blind.

## Saves

- **Checkpoints and snapshots.** The game checkpoints when a run starts, on
  entering Blind Select, before the shop is stocked and at the start of each
  round. Pause > Main Menu, the PSP HOME menu and sleep also snapshot the run
  while you are choosing a hand or on the shop's main screen, and Continue
  resumes in place. A scoring animation that is still running is allowed to
  finish first.
- At any other moment (an open pack, the cash-out screen, a boss
  transition) the last checkpoint stands, so you can lose the actions since
  then.
- A finished run deletes the save.
- Saves older than format v9 are refused and Continue is greyed out. A corrupt
  save is detected by its checksum and removed when Continue fails. A save
  written by a newer version of the game is kept and left untouched.
- **Profiles.** The title screen switches between three profiles, P1 to P3 (Triangle, or the box at the bottom left).
  Each has its own stats and its own run checkpoint, and the choice is
  remembered in `slot.dat` next to `EBOOT.PBP`. Switching is only offered on
  the title screen and drops any active run. P1 is the old single save, so existing saves and the
  legacy import belong to P1. P2 and P3 use `save1.dat` / `profile1.dat` and
  `save2.dat` / `profile2.dat` only as the fallback when the utility fails.
  Settings from Options (including Unlock All) are shared by all profiles;
  stake unlock progress is kept per profile.
- Saves use the native Saved Data Utility in
  `ms0:/PSP/SAVEDATA/PSPALATRO000N/SAVE.BIN`, N = 0 to 2 for P1 to P3
  (PPSSPP: `<memstick>/PSP/SAVEDATA/PSPALATRO000N/`). One checksummed file holds the
  profile and the optional run checkpoint. Legacy `save.dat` and
  `profile.dat` next to `EBOOT.PBP` are imported once and left alone. If the
  utility fails, the game writes those files instead.

## Menus and options

- The pause menu has no "restart with the same seed" entry. Use New Run and
  type the seed.
- **High Contrast Cards** applies on the next launch, because the deck texture
  is loaded once at startup. It loads `8BitDeck_opt2.png` from `Balatro.exe`
  and falls back to the standard sheet if the archive does not have it.
- **Unlock All** (default on) makes every deck and stake selectable. With it
  off, stakes unlock one at a time. Decks, jokers and vouchers are never
  locked.

## Emulation (PPSSPP)

- `editions.png` must be in the game folder. Without it the game prints
  `Error loading "editions.png"` and stops on a black screen, which looks like
  a hang.
- The first launch is slower while the textures are decoded into `cache/`
  (about 14 MB). Later launches read the cache.
- The `Balatro.exe` archive stays open for the whole run. Closing it stalls
  the emulated PSP.
- `make DEBUG=1` builds show an FPS and pad overlay (SELECT hides it).

## Rendering

- Eternal stickers use the game's sprite. Perishable and Rental have no art in
  the v1.0.0n atlas, so they are drawn as coloured badges with the rounds left
  and the $3 rent.
