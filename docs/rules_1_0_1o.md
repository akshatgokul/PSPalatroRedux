# Rules matched to Balatro 1.0.1o

What changed when the C core moved from its mix of 1.0.0n and 1.0.1f rules to 1.0.1o-FULL.
"Lua" is the file and line in the unmodified 1.0.1o source. "Old" is what the port did before this change.

## Jokers

| Joker | Old | New | Lua |
|---|---|---|---|
| 8 Ball | two played 8s always make a Planet | each scored 8 has a 1 in 4 chance of a Tarot; no roll without room | game.lua:394, card.lua:3106 |
| Gros Michel | extinct 1 in 4 | 1 in 6 | game.lua:407, card.lua:3019 |
| Bloodstone | 1 in 3, X2 | 1 in 2, X1.5 | game.lua:491, card.lua:3247 |
| Vagabond | Uncommon, $3 or less | Rare, $4 or less, money read when the hand is played | game.lua:442, card.lua:3743 |
| Madness | every blind | Small and Big Blind only | card.lua:2503 |
| To Do List | new hand after each payout | new hand at the end of the round | card.lua:2975 |
| Ancient Joker | any suit each round | never the same suit twice in a row | common_events.lua:2304 |
| Superposition, Vagabond, Seance | first two before scoring | all three in joker order, so the leftmost takes the last slot | card.lua:3743, 3762, 3787 |
| Sixth Sense | Rare; a debuffed 6 did not count | Uncommon; it counts | game.lua:424, card.lua:2604 |
| Seance | Rare | Uncommon | game.lua:437 |
| Reserved Parking | Uncommon | Common | game.lua:454 |
| Stuntman | Uncommon | Rare | game.lua:512 |
| Burnt Joker | Uncommon | Rare | game.lua:520 |
| The Idol | no effect | X2 per scored card of its rank and suit | game.lua:502, card.lua:3127 |
| Driver's License | no effect | X3 with 16 or more enhanced cards | game.lua:517, card.lua:3943 |
| Cloud 9 | no effect | $1 per 9 in the full deck at cash-out | game.lua:444, card.lua:1661 |
| Satellite | no effect | $1 per different Planet card used this run | game.lua:515, card.lua:1667 |
| Raised Fist | scored once, after the held cards | scored on its held card, so Red Seal and Mime repeat it | card.lua:3320, state_events.lua:814 |
| Flower Pot | ignored debuffed cards | a debuffed card counts by its suit, a debuffed Wild Card does not | card.lua:3814 |
| Yorick | a countdown message on each discard | a message only when the counter fills | card.lua:2788 |
| Riff-raff with Madness or Ceremonial Dagger | could draw the joker just destroyed | cannot, unless Showman is owned | card.lua:2503, 2529 |

Pool order follows the new rarities (`core/pool_data.c`), so shops, packs, Judgement and Wraith give different jokers for a seed than before.

## Scoring and end of round

| Rule | Old | New | Lua |
|---|---|---|---|
| Joker editions | after the joker's effect | Foil and Holographic before it, Polychrome after Baseball Card | state_events.lua:883-940 |
| The Flint | halved the hand before Space Joker levelled it | reads the level afterwards | state_events.lua:641-650 |
| Full House | does not contain a Two Pair | contains one | misc_functions.lua:479 |
| Blue Seal | a random Planet | the Planet of the last hand played | card.lua:1040 |
| Gold cards and Blue Seals held | before the end-of-round jokers, not after a Mr. Bones save | after them, also after a save | state_events.lua:98 |
| Selling a joker that ends the round | skipped end-of-round jokers and held cards | the normal end of round | state_events.lua:98 |

## Poker hand levels

| Hand | Old per level | New per level | Lua |
|---|---|---|---|
| Flush Five | +40 chips, +3 Mult | +50 chips, +3 Mult | game.lua:2002 |
| Flush House | +40 chips, +3 Mult | +40 chips, +4 Mult | game.lua:2003 |
| Straight Flush | +40 chips, +3 Mult | +40 chips, +4 Mult | game.lua:2005 |
| Straight | +30 chips, +2 Mult | +30 chips, +3 Mult | game.lua:2009 |

## Stakes and stickers

| Rule | Old | New | Lua |
|---|---|---|---|
| Gold Stake | -1 hand size | no hand size change, Rental jokers | game.lua:2059 |
| Eternal and Perishable | separate rolls, Perishable not seeded like the game | one roll: above 0.7 Eternal (stake 4+), 0.4 to 0.7 Perishable (stake 7+); keys `etperpoll`, `packetper` | common_events.lua:2137-2145 |
| Rental | not seeded like the game | above 0.7 on its own roll (stake 8); keys `ssjr`, `packssjr` | common_events.lua:2143 |
| Buffoon Packs | no Eternal jokers | the same stickers as the shop | common_events.lua:2137 |
| `perishable_compat` | not checked against 1.0.1o | false for exactly 18 jokers | game.lua:368-520 |
| Timing | all stickers after all jokers | per joker, right after its own effect; one that destroys itself still pays rent | state_events.lua:108-109 |

Rent is $3 and Perishable lasts 5 rounds, as before (game.lua:1914-1915, card.lua:2271, 2278).

## Run, shop and pools

| Rule | Old | New | Lua |
|---|---|---|---|
| First shop | two ordinary packs | the first pack is a normal Buffoon Pack and rolls no key | common_events.lua:1945 |
| Legendary jokers | key `Joker4` plus source and ante | key `Joker4` | common_events.lua:1971, 2052 |
| Tarot pool empty | The Fool | Strength | common_events.lua:2041 |
| All vouchers owned | nothing offered | Blank, which can be bought again | common_events.lua:2046 |
| Next ante's tags and Boss | rolled when the shop is left | rolled at cash-out, before the shop | button_callbacks.lua:2949-2954 |
| Challenge boss bans | done by faking their use count | banned bosses leave the pool, as in the game | common_events.lua:2359 |
| Random seed at Gold Stake | not in the port | see below | misc_functions.lua:219-251 |

### First Buffoon Pack

`math.random(1, 2)` picks between two pictures of the same pack. It reads the state left by the last seeded roll, moved on by every
card built since: 3 calls in `Card:init` (card.lua:47-49) and 1 in `start_materialize` (card.lua:2196, 4335). The whole shop is built in one
event (game.lua:3089), so no animation gets in between, and the port reproduces the picture exactly.

### Gold Stake random seeds

On a random-seed run at Gold Stake the game rolls a new seed until the first Legendary it would give is one without a Gold win. It only does so
when some Legendaries have a Gold win and some do not. The start value comes from the cursor position and hover time, so there is no sequence to
match. The port matches the seed alphabet, the step between tries and the choice.

Wins count per joker only on runs with a random seed and no challenge (state_events.lua:2, misc_functions.lua:1047). They are stored in
profile file version 2. Version 1 files still load, with no wins recorded.

## Options

| Option | Default | What it does | Lua |
|---|---|---|---|
| Display Stake Stickers during Run (`run_stake_stickers`) | off | draws the highest stake won with a joker over its card, face up only | globals.lua:159, card.lua:4497, game.lua:179 |
| Reduced Motion (`reduced_motion`) | off | no idle sway, no `juice_up` (the port's shake and pop), a still background and title | cardarea.lua:439-540, moveable.lua:251, game.lua:2465, blind.lua:215, common_events.lua:1139 |

The stickers are cells of `stickers.png`, which is loaded at boot for Eternal, so they need no extra texture slot or memory.
The fixed tilt of a fanned hand stays with Reduced Motion on, as in the game. Its other uses (cursor tilt, text wobble, screen
shake) are effects the port does not have.

## Saves

Run saves are version 11: the round after the select-blind Jokers, exact XMult sums, The Ox's target, the ranks The Idol and Mail-In Rebate test, and Hiker chips in 32 bits. Older run saves are refused, not deleted. Also stored: the free reroll counter, the current reroll price and an unlimited inflation.

## Checked and already right

Every joker, voucher, tag, tarot, planet, spectral, blind, stake, deck, poker hand and price was compared with 1.0.1o. These items from the task
needed no code change:

| Item | Value | Lua |
|---|---|---|
| Greedy, Lusty, Wrathful, Gluttonous Joker | +3 Mult | game.lua:369-372 |
| Hiker | +5 chips | game.lua:426 |
| Steel Joker | X0.2 per Steel card | game.lua:401 |
| Vampire | X0.1 per enhanced card | game.lua:439 |
| Yorick | X1 per 23 discards | game.lua:524 |
| Square Joker | starts at 0 chips, +4 | game.lua:436 |
| Hanging Chad | 2 retriggers | game.lua:489 |
| Invisible Joker | 2 rounds | game.lua:513 |
| Coupon Tag | the first shop's cards and packs are flagged free | tag.lua:448 |
| The Magician | up to 2 cards | game.lua:534 |
| Challenge bans and the Antimatter voucher | already in `core/challenges.c` | challenges.lua |

Two known gaps were dropped or left:

- The seeded key table grows by about 33 keys per ante: 1401 keys and 28 KB at ante 43, against a 60 KB limit. Nothing to fix.
- Opening the joker collection during a run rolls `to_do` once in the game and not in the port. The menu files were outside this task.
