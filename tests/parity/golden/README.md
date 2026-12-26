# Golden seed-parity files

Output of the real Balatro 1.0.1o-FULL Lua source, run headless by `tools/oracle/`. Never edit by hand.

## Regenerate

From the repo root, in Git Bash. Set `BALATRO_SRC` to the folder with the 1.0.1o Lua; any other version is refused.

```sh
sh tools/oracle/make_golden.sh                                     # all 270 files, then ../pools; JOBS=8 LUAJIT=/path/luajit.exe optional
sh tools/oracle/make_golden.sh tests/parity/golden                 # only the 270 files
sh tools/oracle/make_golden.sh tests/parity/golden 'b_plasma:1:'   # only jobs matching SEED:DECK:STAKE:VARIANT
luajit tools/oracle/scenario.lua OUT_DIR ABCD1234:b_red:1:base     # one file
luajit tools/oracle/check_golden.lua tests/parity/golden/*_s?.jsonl tests/parity/golden/*_skip.jsonl
luajit tools/oracle/check_ref.lua tests/parity/ref.txt             # real misc_functions.lua vs the C-verified reference
luajit tools/oracle/oracle.lua < tests/parity/golden/smoke_in.jsonl
```

## Scenario and call order

`SEED_DECK_sN.jsonl` beats every blind (`base`); `..._skip.jsonl` skips Small and Big each ante (`skip`).
All blinds of antes 1-8 are covered. Nothing is bought. Dollars are set to 10000 after `run_start` so rerolls and packs
are affordable. Profile: everything unlocked and discovered (the game's own "Unlock All"), tutorial complete.
A blind is won by playing the 5 leftmost cards (including any boss-forced card) with chips preset to the requirement.

| Step | Real function | RNG keys, in order (N = ante at that moment) |
|---|---|---|
| `run_start` | `Game:start_run`, then `create_UIBox_blind_select` | `boss`, `VoucherN`, `TagN` (Small), `TagN` (Big), `erratic` x52 (Erratic), `shuffle`, `idolN`, `mailN`, `ancN`, `casN`, `orbital` x3 (Small, Big, Boss) |
| `round_start` | `G.FUNCS.select_blind`, `new_round` | `nrN` shuffle, then 8 cards drawn from the END of `order`; boss keys (`cerulean_bell`, `flipped_card`, `wheel`...) |
| `round_end` | `play_cards_from_highlighted`, `end_round` | `hook` etc.; after a boss the ante goes up first, then `VoucherN`; always `idolN`, `mailN`, `ancN`, `casN` |
| `shop` | `G.FUNCS.cash_out`, `Game:update_shop` | `cashoutN` shuffle; after a boss `TagN` x2, `boss`; per slot `cdtN` then `create_card`; `shop_packN` x2 (x1 in the first shop) |
| `reroll` x3 | `G.FUNCS.reroll_shop` | per slot as in `shop` |
| `pack` x2 | `Card:open`, then `skip_booster` | per card `create_card`; Standard: `stdsetN`, `EnhancedstaN` if enhanced, `frontstaN`, `standard_editionN`, `stdsealN`, `stdsealtypeN` if sealed |
| `blind_select` | `G.FUNCS.toggle_shop`, `update_blind_select` | after a boss: `orbital` x3 |
| `blind_skip` | `G.FUNCS.skip_blind` | keys of the tag gained (e.g. `Joker1topN`, `boss` for Boss Tag) |
| `tag_pack` | `Tag:apply_to_run` | a tag opened a free pack on the blind screen; logged before the event it interrupts |

`create_card`: `soul_TYPEN` (packs only; twice for Spectral) -> `rarityN+append` -> `Joker{rarity}{append}N` -> `_resampleK`
(K from 2, while the pick is `UNAVAILABLE`) -> `etperpollN` (shop) or `packetperN` (Buffoon Pack), at every stake -> `ssjrN` or `packssjrN` (stake 8) -> `edi{append}N`.
The shop after the ante-N boss already uses ante N+1. Rerolled or skipped cards leave `used_jokers`, so they can appear
again; cards still on display cannot.

## Event schema

One JSON object per line. Every event has `ev`, `ante` (when logged) and `rng` (all seeded calls since the previous event).

- `run_start`: `seed deck stake variant hashed_seed rates jokers consumables editions info`, `cards` = `G.playing_cards` in creation order. The first shuffle's result is in the `shuffle` rng entry.
- `round_start`: `blind on_deck hand` (hand in display order, after sorting)
- `round_end`: `blind played hand` (poker hand name) `info`
- `shop`: `jokers vouchers boosters reroll_cost`; `reroll`: `index jokers reroll_cost`
- `pack`: `slot key contents`, plus `hand` for Arcana/Spectral; `tag_pack`: `state contents`, plus `hand`
- `blind_select`: `info`; `blind_skip`: `skipped info`
- `info`: `ante round on_deck dollars boss voucher tag_small tag_big blind_states idol mail ancient castle tags used_vouchers`
- card: `key set cost`, optional `front edition seal eternal perishable rental`. Fronts are `P_CARDS` keys (`S_A`, `H_T`), lists of them are space-joined.

`"s":"nan"` is real: `pseudohash("erratic7LB2WVPK")` divides by zero, the key stays NaN, and every draw is equal
(52 Tens of Spades). A C port must reproduce NaN seeding for the two `7LB2WVPK_b_erratic` files.

`rng` entry: `k` key name, `s` value returned by `pseudoseed` (%.17g), and by `op`:

- `random`: `r` result; `min max` when the game asked for an integer range (Misprint)
- `element`: `n` list size, `p` the draw `math.random(n)` (1-based position after the game's own sort), `i` the key in the unsorted list, `v` the chosen value. Card lists sort by `sort_id`, so `p` and `i` can differ.
- `shuffle`: `n`, `order` resulting list, first to last

`hand_list: true` (`orbital`, `to_do`) has no `v`: those lists are built with `pairs(G.GAME.hands)`, whose order LuaJIT
randomises per process, so only the draw is meaningful, not the hand name. Charm/Meteor Tag packs report no pack key because
the game picks between two art variants with unseeded `math.random`; contents are seeded.

Stickers: Eternal if `etperpoll` > .7 (stake 4+), Perishable if in (.4, .7] (stake 7+), Rental if `ssjr` > .7 (stake 8).

The first pack of the first shop is always a normal Buffoon Pack. Its key ends in `_1` or `_2` by unseeded `math.random`, so treat both as equal.

## Interpreter protocol (`oracle.lua`)

One command per line; each reply has `ok` (or `error`), `rng`, and `keys` (changed `G.GAME.pseudorandom` entries).

- `{"cmd":"start_run","seed":"ABCD1234","deck":"b_red","stake":1}`; optional `"profile":"fresh"` = new save
- `{"cmd":"call","fn":"create_card","args":["Joker",{"$ref":"G.jokers"},null,null,null,null,null,"sho"],"settle":true}`: any global or dotted function; `ret` lists all return values; `settle` runs the event loop until idle
- `{"cmd":"set","path":"GAME.round_resets.ante","value":3}`: path is relative to `G`; `null` clears. Own a joker: `call add_joker ["j_joker"]`. Own a voucher: `set GAME.used_vouchers.v_x true` and `call Card.apply_to_run [null, {"$ref":"G.P_CENTERS.v_x"}]`
- `{"cmd":"act","action":"open_pack","slot":1}`: `select_blind skip_blind win_blind cash_out reroll open_pack skip_pack leave_shop`
- `{"cmd":"state"}`, `{"cmd":"trace","on":true}` (adds ordered `rng_trace`: pseudoseed, randomseed, random)

## Files (events = lines)

Base files have 210 lines; skip files have 82 plus one per `tag_pack`.

```
     210 11111111_b_red_s1.jsonl
      84 11111111_b_red_s1_skip.jsonl
     210 1A2B3C4D_b_red_s1.jsonl
      89 1A2B3C4D_b_red_s1_skip.jsonl
     210 2BVL9EGY_b_red_s1.jsonl
      86 2BVL9EGY_b_red_s1_skip.jsonl
     210 4CXM8KAF_b_red_s1.jsonl
      83 4CXM8KAF_b_red_s1_skip.jsonl
     210 5N6DLPZW_b_red_s1.jsonl
      87 5N6DLPZW_b_red_s1_skip.jsonl
     210 7LB2WVPK_b_abandoned_s1.jsonl
      84 7LB2WVPK_b_abandoned_s1_skip.jsonl
     210 7LB2WVPK_b_anaglyph_s1.jsonl
      86 7LB2WVPK_b_anaglyph_s1_skip.jsonl
     210 7LB2WVPK_b_black_s1.jsonl
      84 7LB2WVPK_b_black_s1_skip.jsonl
     210 7LB2WVPK_b_blue_s1.jsonl
      84 7LB2WVPK_b_blue_s1_skip.jsonl
     210 7LB2WVPK_b_checkered_s1.jsonl
      84 7LB2WVPK_b_checkered_s1_skip.jsonl
     210 7LB2WVPK_b_erratic_s1.jsonl
      84 7LB2WVPK_b_erratic_s1_skip.jsonl
     210 7LB2WVPK_b_ghost_s1.jsonl
      84 7LB2WVPK_b_ghost_s1_skip.jsonl
     210 7LB2WVPK_b_green_s1.jsonl
      84 7LB2WVPK_b_green_s1_skip.jsonl
     210 7LB2WVPK_b_magic_s1.jsonl
      84 7LB2WVPK_b_magic_s1_skip.jsonl
     210 7LB2WVPK_b_nebula_s1.jsonl
      84 7LB2WVPK_b_nebula_s1_skip.jsonl
     210 7LB2WVPK_b_painted_s1.jsonl
      84 7LB2WVPK_b_painted_s1_skip.jsonl
     210 7LB2WVPK_b_plasma_s1.jsonl
      84 7LB2WVPK_b_plasma_s1_skip.jsonl
     210 7LB2WVPK_b_red_s1.jsonl
      84 7LB2WVPK_b_red_s1_skip.jsonl
     210 7LB2WVPK_b_red_s2.jsonl
      84 7LB2WVPK_b_red_s2_skip.jsonl
     210 7LB2WVPK_b_red_s3.jsonl
      84 7LB2WVPK_b_red_s3_skip.jsonl
     210 7LB2WVPK_b_red_s4.jsonl
      84 7LB2WVPK_b_red_s4_skip.jsonl
     210 7LB2WVPK_b_red_s5.jsonl
      84 7LB2WVPK_b_red_s5_skip.jsonl
     210 7LB2WVPK_b_red_s6.jsonl
      84 7LB2WVPK_b_red_s6_skip.jsonl
     210 7LB2WVPK_b_red_s7.jsonl
      84 7LB2WVPK_b_red_s7_skip.jsonl
     210 7LB2WVPK_b_red_s8.jsonl
      84 7LB2WVPK_b_red_s8_skip.jsonl
     210 7LB2WVPK_b_yellow_s1.jsonl
      84 7LB2WVPK_b_yellow_s1_skip.jsonl
     210 7LB2WVPK_b_zodiac_s1.jsonl
      84 7LB2WVPK_b_zodiac_s1_skip.jsonl
     210 8H4TNWLC_b_abandoned_s1.jsonl
      86 8H4TNWLC_b_abandoned_s1_skip.jsonl
     210 8H4TNWLC_b_anaglyph_s1.jsonl
      87 8H4TNWLC_b_anaglyph_s1_skip.jsonl
     210 8H4TNWLC_b_black_s1.jsonl
      86 8H4TNWLC_b_black_s1_skip.jsonl
     210 8H4TNWLC_b_blue_s1.jsonl
      86 8H4TNWLC_b_blue_s1_skip.jsonl
     210 8H4TNWLC_b_checkered_s1.jsonl
      86 8H4TNWLC_b_checkered_s1_skip.jsonl
     210 8H4TNWLC_b_erratic_s1.jsonl
      86 8H4TNWLC_b_erratic_s1_skip.jsonl
     210 8H4TNWLC_b_ghost_s1.jsonl
      86 8H4TNWLC_b_ghost_s1_skip.jsonl
     210 8H4TNWLC_b_green_s1.jsonl
      86 8H4TNWLC_b_green_s1_skip.jsonl
     210 8H4TNWLC_b_magic_s1.jsonl
      86 8H4TNWLC_b_magic_s1_skip.jsonl
     210 8H4TNWLC_b_nebula_s1.jsonl
      86 8H4TNWLC_b_nebula_s1_skip.jsonl
     210 8H4TNWLC_b_painted_s1.jsonl
      86 8H4TNWLC_b_painted_s1_skip.jsonl
     210 8H4TNWLC_b_plasma_s1.jsonl
      86 8H4TNWLC_b_plasma_s1_skip.jsonl
     210 8H4TNWLC_b_red_s1.jsonl
      86 8H4TNWLC_b_red_s1_skip.jsonl
     210 8H4TNWLC_b_yellow_s1.jsonl
      86 8H4TNWLC_b_yellow_s1_skip.jsonl
     210 8H4TNWLC_b_zodiac_s1.jsonl
      86 8H4TNWLC_b_zodiac_s1_skip.jsonl
     210 9YRG2TLE_b_red_s1.jsonl
      86 9YRG2TLE_b_red_s1_skip.jsonl
     210 A8WN7BHX_b_red_s1.jsonl
      87 A8WN7BHX_b_red_s1_skip.jsonl
     210 ABCD1234_b_abandoned_s1.jsonl
      84 ABCD1234_b_abandoned_s1_skip.jsonl
     210 ABCD1234_b_anaglyph_s1.jsonl
      85 ABCD1234_b_anaglyph_s1_skip.jsonl
     210 ABCD1234_b_black_s1.jsonl
      84 ABCD1234_b_black_s1_skip.jsonl
     210 ABCD1234_b_blue_s1.jsonl
      84 ABCD1234_b_blue_s1_skip.jsonl
     210 ABCD1234_b_checkered_s1.jsonl
      84 ABCD1234_b_checkered_s1_skip.jsonl
     210 ABCD1234_b_erratic_s1.jsonl
      84 ABCD1234_b_erratic_s1_skip.jsonl
     210 ABCD1234_b_ghost_s1.jsonl
      84 ABCD1234_b_ghost_s1_skip.jsonl
     210 ABCD1234_b_green_s1.jsonl
      84 ABCD1234_b_green_s1_skip.jsonl
     210 ABCD1234_b_magic_s1.jsonl
      84 ABCD1234_b_magic_s1_skip.jsonl
     210 ABCD1234_b_nebula_s1.jsonl
      84 ABCD1234_b_nebula_s1_skip.jsonl
     210 ABCD1234_b_painted_s1.jsonl
      84 ABCD1234_b_painted_s1_skip.jsonl
     210 ABCD1234_b_plasma_s1.jsonl
      84 ABCD1234_b_plasma_s1_skip.jsonl
     210 ABCD1234_b_red_s1.jsonl
      84 ABCD1234_b_red_s1_skip.jsonl
     210 ABCD1234_b_red_s2.jsonl
      84 ABCD1234_b_red_s2_skip.jsonl
     210 ABCD1234_b_red_s3.jsonl
      84 ABCD1234_b_red_s3_skip.jsonl
     210 ABCD1234_b_red_s4.jsonl
      84 ABCD1234_b_red_s4_skip.jsonl
     210 ABCD1234_b_red_s5.jsonl
      84 ABCD1234_b_red_s5_skip.jsonl
     210 ABCD1234_b_red_s6.jsonl
      84 ABCD1234_b_red_s6_skip.jsonl
     210 ABCD1234_b_red_s7.jsonl
      84 ABCD1234_b_red_s7_skip.jsonl
     210 ABCD1234_b_red_s8.jsonl
      84 ABCD1234_b_red_s8_skip.jsonl
     210 ABCD1234_b_yellow_s1.jsonl
      84 ABCD1234_b_yellow_s1_skip.jsonl
     210 ABCD1234_b_zodiac_s1.jsonl
      84 ABCD1234_b_zodiac_s1_skip.jsonl
     210 C1KQ8MZP_b_red_s1.jsonl
      84 C1KQ8MZP_b_red_s1_skip.jsonl
     210 D6FJ5VSU_b_red_s1.jsonl
      88 D6FJ5VSU_b_red_s1_skip.jsonl
     210 FV9J2SUD_b_red_s1.jsonl
      86 FV9J2SUD_b_red_s1_skip.jsonl
     210 G3ZJ5PDS_b_abandoned_s1.jsonl
      84 G3ZJ5PDS_b_abandoned_s1_skip.jsonl
     210 G3ZJ5PDS_b_anaglyph_s1.jsonl
      84 G3ZJ5PDS_b_anaglyph_s1_skip.jsonl
     210 G3ZJ5PDS_b_black_s1.jsonl
      84 G3ZJ5PDS_b_black_s1_skip.jsonl
     210 G3ZJ5PDS_b_blue_s1.jsonl
      84 G3ZJ5PDS_b_blue_s1_skip.jsonl
     210 G3ZJ5PDS_b_checkered_s1.jsonl
      84 G3ZJ5PDS_b_checkered_s1_skip.jsonl
     210 G3ZJ5PDS_b_erratic_s1.jsonl
      84 G3ZJ5PDS_b_erratic_s1_skip.jsonl
     210 G3ZJ5PDS_b_ghost_s1.jsonl
      84 G3ZJ5PDS_b_ghost_s1_skip.jsonl
     210 G3ZJ5PDS_b_green_s1.jsonl
      84 G3ZJ5PDS_b_green_s1_skip.jsonl
     210 G3ZJ5PDS_b_magic_s1.jsonl
      84 G3ZJ5PDS_b_magic_s1_skip.jsonl
     210 G3ZJ5PDS_b_nebula_s1.jsonl
      84 G3ZJ5PDS_b_nebula_s1_skip.jsonl
     210 G3ZJ5PDS_b_painted_s1.jsonl
      84 G3ZJ5PDS_b_painted_s1_skip.jsonl
     210 G3ZJ5PDS_b_plasma_s1.jsonl
      84 G3ZJ5PDS_b_plasma_s1_skip.jsonl
     210 G3ZJ5PDS_b_red_s1.jsonl
      84 G3ZJ5PDS_b_red_s1_skip.jsonl
     210 G3ZJ5PDS_b_yellow_s1.jsonl
      84 G3ZJ5PDS_b_yellow_s1_skip.jsonl
     210 G3ZJ5PDS_b_zodiac_s1.jsonl
      84 G3ZJ5PDS_b_zodiac_s1_skip.jsonl
     210 HB3X4NWA_b_red_s1.jsonl
      85 HB3X4NWA_b_red_s1_skip.jsonl
     210 JKER2345_b_red_s1.jsonl
      87 JKER2345_b_red_s1_skip.jsonl
     210 K9QF7M3X_b_abandoned_s1.jsonl
      86 K9QF7M3X_b_abandoned_s1_skip.jsonl
     210 K9QF7M3X_b_anaglyph_s1.jsonl
      88 K9QF7M3X_b_anaglyph_s1_skip.jsonl
     210 K9QF7M3X_b_black_s1.jsonl
      86 K9QF7M3X_b_black_s1_skip.jsonl
     210 K9QF7M3X_b_blue_s1.jsonl
      86 K9QF7M3X_b_blue_s1_skip.jsonl
     210 K9QF7M3X_b_checkered_s1.jsonl
      86 K9QF7M3X_b_checkered_s1_skip.jsonl
     210 K9QF7M3X_b_erratic_s1.jsonl
      86 K9QF7M3X_b_erratic_s1_skip.jsonl
     210 K9QF7M3X_b_ghost_s1.jsonl
      86 K9QF7M3X_b_ghost_s1_skip.jsonl
     210 K9QF7M3X_b_green_s1.jsonl
      86 K9QF7M3X_b_green_s1_skip.jsonl
     210 K9QF7M3X_b_magic_s1.jsonl
      86 K9QF7M3X_b_magic_s1_skip.jsonl
     210 K9QF7M3X_b_nebula_s1.jsonl
      86 K9QF7M3X_b_nebula_s1_skip.jsonl
     210 K9QF7M3X_b_painted_s1.jsonl
      86 K9QF7M3X_b_painted_s1_skip.jsonl
     210 K9QF7M3X_b_plasma_s1.jsonl
      86 K9QF7M3X_b_plasma_s1_skip.jsonl
     210 K9QF7M3X_b_red_s1.jsonl
      86 K9QF7M3X_b_red_s1_skip.jsonl
     210 K9QF7M3X_b_red_s2.jsonl
      86 K9QF7M3X_b_red_s2_skip.jsonl
     210 K9QF7M3X_b_red_s3.jsonl
      86 K9QF7M3X_b_red_s3_skip.jsonl
     210 K9QF7M3X_b_red_s4.jsonl
      86 K9QF7M3X_b_red_s4_skip.jsonl
     210 K9QF7M3X_b_red_s5.jsonl
      86 K9QF7M3X_b_red_s5_skip.jsonl
     210 K9QF7M3X_b_red_s6.jsonl
      86 K9QF7M3X_b_red_s6_skip.jsonl
     210 K9QF7M3X_b_red_s7.jsonl
      86 K9QF7M3X_b_red_s7_skip.jsonl
     210 K9QF7M3X_b_red_s8.jsonl
      86 K9QF7M3X_b_red_s8_skip.jsonl
     210 K9QF7M3X_b_yellow_s1.jsonl
      86 K9QF7M3X_b_yellow_s1_skip.jsonl
     210 K9QF7M3X_b_zodiac_s1.jsonl
      86 K9QF7M3X_b_zodiac_s1_skip.jsonl
     210 LE7Y9RGT_b_red_s1.jsonl
      85 LE7Y9RGT_b_red_s1_skip.jsonl
     210 M8PZ3KCQ_b_red_s1.jsonl
      84 M8PZ3KCQ_b_red_s1_skip.jsonl
     210 PSPARITY_b_red_s1.jsonl
      87 PSPARITY_b_red_s1_skip.jsonl
     210 PZ5M1CQK_b_red_s1.jsonl
      82 PZ5M1CQK_b_red_s1_skip.jsonl
     210 RT4G3YEL_b_red_s1.jsonl
      89 RT4G3YEL_b_red_s1_skip.jsonl
     210 T5SD6FUJ_b_red_s1.jsonl
      86 T5SD6FUJ_b_red_s1_skip.jsonl
     210 TESTSEED_b_red_s1.jsonl
      88 TESTSEED_b_red_s1_skip.jsonl
     210 TUTORIAL_b_red_s1.jsonl
      87 TUTORIAL_b_red_s1_skip.jsonl
     210 US2D6JFV_b_red_s1.jsonl
      84 US2D6JFV_b_red_s1_skip.jsonl
     210 UV6E2YRB_b_abandoned_s1.jsonl
      87 UV6E2YRB_b_abandoned_s1_skip.jsonl
     210 UV6E2YRB_b_anaglyph_s1.jsonl
      89 UV6E2YRB_b_anaglyph_s1_skip.jsonl
     210 UV6E2YRB_b_black_s1.jsonl
      87 UV6E2YRB_b_black_s1_skip.jsonl
     210 UV6E2YRB_b_blue_s1.jsonl
      87 UV6E2YRB_b_blue_s1_skip.jsonl
     210 UV6E2YRB_b_checkered_s1.jsonl
      87 UV6E2YRB_b_checkered_s1_skip.jsonl
     210 UV6E2YRB_b_erratic_s1.jsonl
      87 UV6E2YRB_b_erratic_s1_skip.jsonl
     210 UV6E2YRB_b_ghost_s1.jsonl
      87 UV6E2YRB_b_ghost_s1_skip.jsonl
     210 UV6E2YRB_b_green_s1.jsonl
      87 UV6E2YRB_b_green_s1_skip.jsonl
     210 UV6E2YRB_b_magic_s1.jsonl
      87 UV6E2YRB_b_magic_s1_skip.jsonl
     210 UV6E2YRB_b_nebula_s1.jsonl
      87 UV6E2YRB_b_nebula_s1_skip.jsonl
     210 UV6E2YRB_b_painted_s1.jsonl
      87 UV6E2YRB_b_painted_s1_skip.jsonl
     210 UV6E2YRB_b_plasma_s1.jsonl
      87 UV6E2YRB_b_plasma_s1_skip.jsonl
     210 UV6E2YRB_b_red_s1.jsonl
      87 UV6E2YRB_b_red_s1_skip.jsonl
     210 UV6E2YRB_b_yellow_s1.jsonl
      87 UV6E2YRB_b_yellow_s1_skip.jsonl
     210 UV6E2YRB_b_zodiac_s1.jsonl
      87 UV6E2YRB_b_zodiac_s1_skip.jsonl
     210 WQ7R1NHT_b_red_s1.jsonl
      83 WQ7R1NHT_b_red_s1_skip.jsonl
     210 XN4W7HBA_b_red_s1.jsonl
      88 XN4W7HBA_b_red_s1_skip.jsonl
     210 ZZZZZZZZ_b_red_s1.jsonl
      85 ZZZZZZZZ_b_red_s1_skip.jsonl
      22 smoke_in.jsonl
   39883 total
```
