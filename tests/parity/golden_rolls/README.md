# Golden files for in-round rolls

Output of the real Balatro 1.0.1o-FULL Lua, run headless by `tools/oracle/`. Never edit by hand. `../golden/` covers the
plain shop loop; these files cover every other seeded roll. `SITES.md` lists all call sites and which file proves each one.

## Regenerate

From the repo root, in Git Bash. Set `BALATRO_SRC` to the folder with the 1.0.1o Lua; any other version is refused.

```sh
sh tools/oracle/make_rolls.sh tests/parity/golden_rolls            # all files, about 30 s; JOBS=9 LUAJIT=... optional
sh tools/oracle/make_rolls.sh tests/parity/golden_rolls '^glass$'  # one site
luajit tools/oracle/check_rolls.lua tests/parity/golden_rolls/*.jsonl
luajit tools/oracle/sites.lua $BALATRO_SRC tests/parity/golden_rolls/*.jsonl > tests/parity/golden_rolls/SITES.md
```

To add a case, edit `tools/oracle/roll_cases.lua` (setup, button to press, seed windows), then run the commands above.
`check_rolls.lua` does not load the game: it replays every roll from the seed, then compares rolls with outcomes.

## One line = one case

| Field | Meaning |
|---|---|
| `site` `case` `branch` | file name, scenario, expected branch. For chance sites `hit`/`miss` describes the FIRST roll of the key |
| `seed` `deck` `stake` `challenge` | the run |
| `before` | full state just before the action |
| `action` | the button pressed, see below |
| `key_state` | `G.GAME.pseudorandom[key]` before the action, for the keys used. A key that is absent is fresh: start it from `pseudohash(key..seed)` |
| `rng` | every seeded roll of the action, in order |
| `effects` | what the real functions returned, in order |
| `after` | only the `before` fields that changed (`null` = gone). `start_run` cases have no `before`, and `after` is the full state |
| `diff` | `destroyed`, `created`, `modified` cards over deck, hand, discard, jokers and consumables |
| `chance` | `key`, `odds`, `hits` = successes observed in the game. A roll succeeds if `r < before.probability/odds`. `first`: only the first roll of the key is the chance roll. `fixed`: the probability is always 1/odds |

**Cards** are strings: `12:S_A+m_glass+foil+Red+debuff`. First an id, then the front (`S_A` = ace of spades, `T` = ten) or, for
jokers and consumables, the center key; then, if present: enhancement, edition, seal (capitalised), `eternal`, `perishable`, `rental`, `debuff`,
`flipped`, `forced`. Ids in `before` follow the game's `sort_id` order, so sorting by id gives the order used by
`pseudorandom_element` and `pseudoshuffle`. Cards made later get higher numbers in the order they were first seen.

**Order of the lists**: `hand` and `jokers` left to right. `deck`: cards are drawn from the END. `playing` cards scored left to right.

**`rng` entries**: `k` key, `s` value of `pseudoseed`, `at` Lua lines (the last one rolls, the ones before it called shared
helpers), `op`:

- `random`: `r` result; `min` `max` for an integer range (Misprint)
- `element`: `n` list size, `p` = `math.random(n)`, 1-based position after the game's own sort; `v` value; `id` if it is a card;
  `i` the key in the unsorted list. For card fronts (`cert_fr`, `marb_fr`, `front...`, `erratic`) `i` is the front and there is no `v`
- `shuffle`: `order` first to last; `pos[i]` = 1-based rank by id, within the shuffled list, of the card that ends up at `i`

**`effects`**: `joker` (non-nil `calculate_joker`, by the outermost joker when Blueprint copies), `lucky_mult`, `p_dollars`,
`stay_flipped` (card enters the hand face down), `create_card` (`type`, `append` = key suffix, `rarity`, `legendary`, `forced`).

**State**: `used` = `G.GAME.used_jokers` (keys left out of pools), `levels` and `played` list only hands that differ from 1 and 0,
`visible_hands` in `pairs()` order, `joker_state` by joker id, `rates` for shop slots, `orbital` = hands of the ante's Orbital Tags.

## Setting a case up in C

1. Set the run seed. For each entry of `key_state`, set that key's state; leave the others fresh.
2. Load `before`: cards by id into deck, hand, jokers and consumables, `used`, `probability`, ante, slots, hand levels, `rates`, vouchers.
3. Do the action: `play`/`discard` (`cards` = ids), `use` (`consumable`, `cards` = highlighted ids), `sell`, `select_blind`,
   `win`, `cash_out`, `reroll`, `buy_voucher`, `leave_shop`, `skip_blind`, `open_pack` (`slot`), `reroll_boss`, `add_joker`, `start_run`,
   `view_collection_page`.
4. Compare your rolls with `rng` (key, `s`, result, order), then the outcome with `diff` and `after`.

Setups are built through the game's own setters, then pressed through the real button handlers. So hands may hold a front twice;
trust the lists, not a 52-card deck. In `play` and `discard` cases `blind_chips` is 1e9 so the round goes on. `win` plays the first
5 cards with the score already met, so no scoring chance is involved unless `rng` shows it. Boss and tag were picked with the
game's `G.FORCE_BOSS`/`G.FORCE_TAG` switches, so `boss` is not rolled at run start in those cases.

## Facts that are easy to miss

- Order within one scoring card: `lucky_mult`, `lucky_money`, then jokers left to right; again for every retrigger. `glass` comes after
  all jokers, one roll per scoring glass card, whatever the retriggers. Held cards (Reserved Parking) come between.
- Wheel of Fortune uses one key three times: chance, joker, edition. Familiar and Incantation use one key for rank, then suit.
- `create_card` for a joker always polls the edition, even for forced rarities. The Soul also rolls a rarity and ignores it.
- 8 Ball and Purple Seal both make Tarots with the suffix `8ba`, so they share the key `Tarot8ba1`. 8 Ball first rolls `8ball`, once per
  scored 8 and retrigger, and not at all when consumables are full.
- Blue Seal rolls nothing: it makes the planet of the last played hand.
- A legendary joker uses the key `Joker4`, without suffix or ante. The first one is therefore fixed by the seed (`soul.jsonl`).
- Every joker made for the shop or a Buffoon Pack polls a sticker at every stake (`etperpollN`, `packetperN`), before its edition. `ssjrN` and
  `packssjrN` (Rental) are rolled at stake 8 only. A sticker the joker does not allow is simply lost.
- The Ancient Joker suit is picked from the other three suits; only the first roll of a run has four choices.
- Banned bosses of a challenge are missing from the `boss` list (`reroll_boss.jsonl`, case `jokerless_bans_bosses`).
- Every new To Do List card rolls `to_do`: shop display, Ankh and Invisible Joker copies (result then replaced by the original's
  hand), and even the collection page that shows it (case `collection_page_rolls_too`).
- The Hook rolls after the played cards left the hand, before scoring. Its discards trigger Purple Seals but not Burnt Joker.
- With all cards Stone, round end rolls only `ancN`. Idol, Mail and Castle keys are not touched.
- After a boss, cash out rolls both tags and the boss of the new ante, before the shop. Leaving the shop only rolls `orbital`.
- After a boss, the ante goes up before the voucher and the four round-end rolls, so they use the new ante.
- With Illusion, `illusion` is rolled for every shop slot, also when the slot becomes a joker.
- X-ray Vision ignores Oops! All 6s.
- `to_do` and `orbital` depend on the `pairs()` order of the hands table, which the shipped `lua51.dll` keeps fixed.
  `tools/oracle/hand_order.ps1` reads it from that dll. A run continued from a save rebuilds the table, so its order may differ; not covered.
