# In-round seeded rolls: Lua site -> port

Real game: Balatro 1.0.0n (`balatro_src/`). `N` = `probabilities.normal` (doubles per active Oops! All 6s), `A` = ante.
Check: `tests/parity/rolls/run.sh` (needs `golden_rolls/` from the oracle track).

Status: **ok** = replayed against the golden files. **ok, by reading** = follows the Lua, no golden case. **GAP** = differs on purpose or is missing.

Files: `ae` = src/automated_events.c, `j` = src/core/jokers.c, `s` = src/core/spectral.c, `b` = src/core/blinds.c.

## Scoring

| Lua | Key | Roll | Port | Status |
|---|---|---|---|---|
| card.lua:944 | `lucky_mult` | < N/5, every scoring repeat | ae `automated_event_score`, Enhancements | ok (base, Oops, Red Seal, debuffed) |
| card.lua:1024 | `lucky_money` | < N/15, always after `lucky_mult` | same | ok |
| state_events.lua:954 | `glass` | < N/4, once per scoring Glass card | ae CHECK_GLASS_CARDS | ok; a Glass 6 eaten by Sixth Sense also rolls (by reading) |
| card.lua:3074 | `business` | face, then < N/2 | ae Business Card | ok |
| card.lua:3146 | `bloodstone` | Heart, then < N/3 | ae Bloodstone | ok; pays X1.5 (1.0.1f), the game X2 |
| card.lua:3201 | `parking` | held face, then < N/2 | ae Reserved Parking | ok, also with Mime (a miss stops the repeats) |
| card.lua:3317 | `space` | < N/4 before scoring, copies roll too | ae Space Joker | ok |
| card.lua:3395 | `to_do` | after a pay-out, current hand excluded | ae `reroll_to_do_lists` | ok |
| card.lua:3608 | `misprint` | int 0..23 | ae Misprint | ok |
| card.lua:3681 | `Tarotvag<A>` | $3 or less | ae Vagabond | ok |
| card.lua:3705 | `Tarotsup<A>` | Straight with a scoring Ace | ae Superposition | ok |
| card.lua:3725 | `Spectralsea<A>` | Straight Flush | ae Seance | ok |
| card.lua:2538 | `Spectralsixth<A>` | first hand is a single 6 | ae Sixth Sense | ok |
| card.lua:3661 | `Planet8ba<A>` | 2+ eights played (scoring or not), no chance roll | ae 8 Ball | ok |

## Discard, end of round

| Lua | Key | Roll | Port | Status |
|---|---|---|---|---|
| card.lua:2208 | `Tarot8ba<A>` | Purple Seal, also The Hook's discards | ae `automated_event_discard`, Hook block | ok |
| card.lua:1003 | `Planetblusl<A>` | Blue Seal: random Planet, every repeat | ae SCORE_HAND_2 | ok |
| card.lua:2938 | `gros_michel` | < N/4 | ae SCORE_END_ROUND_JOKERS | ok |
| card.lua:2938 | `cavendish` | < N/1000 | same | ok |
| common_events.lua:2271 | `idol<A>` | no Stone cards; not rolled if all are Stone | j `joker_draw_round_targets` | ok (raised ante after a boss) |
| common_events.lua:2287 | `mail<A>` | same | same | ok |
| common_events.lua:2294 | `anc<A>` | Spades, Hearts, Clubs, Diamonds; may repeat | same | ok |
| common_events.lua:2307 | `cas<A>` | no Stone cards | same | ok |

## Blind select, first hand

| Lua | Key | Roll | Port | Status |
|---|---|---|---|---|
| card.lua:2510 | `marb_fr` | front of the Stone card | ae Marble Joker | ok |
| card.lua:2478 | `Tarotcar<A>` | room | ae Cartomancer | ok |
| card.lua:2462 | `Joker1rif<A>`, `edirif<A>` | up to 2, created after all jokers | ae Riff-raff, AFTER_JOKERS | ok |
| card.lua:2436 | `madness` | other jokers, no Eternal | ae Madness, j `joker_madness_pick` | ok; also on Boss Blinds (golden cases replayed as The Wall) |
| card.lua:2395, 2397 | `cert_fr`, `certsl` | > .75 Red, > .5 Blue, > .25 Gold, else Purple | j `joker_certificate_create_card` | ok |

## Boss Blinds

| Lua | Key | Port | Status |
|---|---|---|---|
| blind.lua:197-201 | `aajk` x3 | b `blind_on_start` (Amber Acorn) | ok |
| blind.lua:475 | `hook` x2 | b `blind_on_press_play` | ok |
| blind.lua:583 | `cerulean_bell` | b `blind_on_drawn_to_hand` | ok |
| blind.lua:594 | `crimson_heart` | b `blind_on_drawn_to_hand` | ok |
| blind.lua:608 | `wheel` < N/7, every card drawn | b `blind_stay_flipped` | ok |

The Mouth, Verdant Leaf and the other bosses roll nothing.

## Consumables and selling

| Lua | Key | Port | Status |
|---|---|---|---|
| card.lua:1418, 1421, 1432 | `wheel_of_fortune` x3: chance < N/4, joker, edition | ae Wheel of Fortune | ok |
| card.lua:1354 | `Tarotemp<A>`, `Planetpri<A>` | ae USE_TAROT_CREATE_CONSUMABLES | ok |
| card.lua:1366 | `rarity<A>jud`, `Joker<R>jud<A>`, `edijud<A>` | ae Judgement | ok |
| card.lua:1366 | `rarity<A>sou` (ignored), `Joker4sou<A>`, `edisou<A>` | ae `automated_event_apply_spectral` | ok |
| card.lua:1405 | `Joker3wra<A>`, `ediwra<A>` | same | ok |
| card.lua:1325 | none (The Fool) | ae The Fool | ok |
| card.lua:1143 | `aura` | s Aura | ok |
| card.lua:1181, 1195 | `sigil`, `ouija` | s | ok |
| card.lua:1241-1284 | `random_destroy`, `familiar_create`, `grim_create`, `incantation_create`, `spe_card` | s `use_destroy_and_create` | ok |
| card.lua:1292 | `immolate` | s Immolate | ok |
| card.lua:1382, 1393 | `ankh_choice`, then `to_do` for a To Do List | s Ankh | ok |
| card.lua:1421 | `ectoplasm`, `hex` | s | ok |
| card.lua:2311, 2312 | `invisible`, then `to_do` for a To Do List | j `joker_invisible_on_sell` | ok |
| card.lua:2345 | `perkeo` | j `joker_perkeo_duplicate_consumable` | ok |
| card.lua:2265, 2271 | `halu<A>` < N/2, `Tarothal<A>` after the pack | ae `automated_event_open_booster` | ok |

## Shared

| Lua | Port | Status |
|---|---|---|
| common_events.lua:1965, 2053, 2110, 2114 (`create_card`, `_resample2`...) | j `joker_draw_consumable`, `joker_draw_new` | ok; also 4000 random states against core/balapool.c (`pools.c`) |
| card.lua:310 (`to_do` on creation) | j `joker_draw_new` | ok |
| card.lua:310, collection screen | none | **GAP**: opening the collection does not roll `to_do` |

## Not here: the flow track

Deck shuffles (`nr`, `cashout`, `shuffle`), boss, voucher, tags, shop, packs, `flipped_card` (X-ray Vision), `erratic`,
`orbital`, `false_to_do`. The runner skips those golden files and ignores those keys.

## Order limits

- Jokers and consumables have no `sort_id` in the port, so `madness`, `invisible`, `perkeo`, `ankh_choice`, `wheel_of_fortune`,
  `ectoplasm`, `hex`, `crimson_heart` and `aajk` use the slot order. Same as the game until the player reorders them
  (or Amber Acorn does). No golden case reorders jokers first.
- Playing cards use their index in `all_cards`. A card bought in the shop or taken from a pack got its `sort_id` when it was
  displayed, so it can differ if another card was created in between.
- Vagabond, 8 Ball and Superposition fill consumable slots in joker order, but Seance always after them; it matters only if
  Seance competes with one of them for the last slot.
