# Known issues

Where PSPalatroRedux differs from Balatro 1.0.1o-FULL, and what is not done
yet. Anything not listed here aims to match the game. What changed to get
there is in [docs/rules_1_0_1o.md](docs/rules_1_0_1o.md).

## Not in this port

- **Collection.** There is no collection screen, so stake stickers show on
  jokers in a run (owned, shop and packs) but there is no list of them all.
  Opening the joker collection during a run also rolls a new To Do List hand
  in the game; that roll cannot happen here.
- **Deck stickers.** Wins are recorded per joker, not per deck, so deck backs
  carry no stake sticker.
- **Unlocks.** Jokers, vouchers and decks are never locked. Only stakes can be,
  with **Unlock All** off, and they unlock for all decks at once.
- **Restart with the same seed.** The pause menu has no entry for it. Use New
  Run and type the seed. A typed seed records no joker wins, as in the game.

## Game rules

- **Ante 39 and later** (on all three scalings) have their blind score capped
  at `DBL_MAX`, about 1.8e308. The game's own formula overflows there and gives
  a blind that cannot be beaten.

## Display

- **Seals** work but are not drawn on the cards or named in the card's hint.
- **Legendary Jokers and The Soul** are drawn without the art that floats above
  the card.
- **Perishable and Rental** are coloured badges with the rounds left and the $3
  rent, not the game's round icons. Eternal and the stake stickers use the
  game's art.
- **Scores** are whole numbers below 1e11 and `1.23e12` style above, where the
  game shows `1.230e12`.
- **Background.** It is a slowly turning picture, not the game's live shader.
- **High Contrast Cards** applies on the next launch, because the deck texture
  is loaded once at startup.
- **Reduced Motion** stops what it stops in the game: card sway, the shake and
  pop of triggered cards, the background and the floating title. Cards still
  travel, and score popups still grow, as they do in the game. **Card Motion**
  is this port's own older option and only stops the sway.

## Saves

- **Run saves older than format v10 are refused** and Continue is greyed out.
  Profiles (stats, stake unlocks) from older versions still load, with no joker
  wins recorded.
- **Checkpoints and snapshots.** The game checkpoints when a run starts, on
  entering Blind Select, before the shop is stocked and at the start of each
  round. Pause > Main Menu, the PSP HOME menu and sleep also snapshot the run
  while you are choosing a hand or on the shop's main screen. At any other
  moment (an open pack, the cash-out screen, a boss transition) the last
  checkpoint stands, so you can lose the actions since then.
- A corrupt save is detected by its checksum and removed when Continue fails. A
  save written by a newer version of the game is kept and left untouched.
- Settings from Options (including Unlock All) are shared by the three
  profiles. Stats, joker wins, stake unlocks and the run are kept per profile.

## Emulation (PPSSPP)

- `editions.png` must be in the game folder. Without it the game prints
  `Error loading "editions.png"` and stops on a black screen, which looks like
  a hang.
- The first launch is slower while the textures are decoded into `cache/`
  (about 14 MB). Later launches read the cache.
- The `Balatro.exe` archive stays open for the whole run. Closing it stalls
  the emulated PSP.
- `make DEBUG=1` builds show an FPS and pad overlay (SELECT hides it).
