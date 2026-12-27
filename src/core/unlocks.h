#pragma once

// core/unlocks.h — what a run unlocks and discovers in the active profile (common_events.lua:1163 check_for_unlock,
// unlock_card, discover_card, misc_functions.lua:1427 inc_career_stat), and what the pools may draw from it.
// Seeded and challenge runs record nothing, but draw from the same locks.

#include <stdbool.h>

#include "balapool.h"
#include "profile.h"
#include "state.h"

// NULL (the start value): everything is unlocked and nothing is recorded.
void unlocks_set_profile(struct Profile *profile);

// Unlock conditions on career counters, which the game only reads in its main menu (game.lua:1690-1694).
void unlocks_check_career(struct Profile *profile);

// Conditions the run state meets right now: Jokers and consumables held, deck contents, money, ante, Vouchers.
void unlocks_check_run(const struct GameState *state);
void unlocks_fill_pools(BalaState *st);

void unlocks_count(const struct GameState *state, enum ProfileCounter counter, int amount);

void unlocks_discover(const struct GameState *state, int center);
void unlocks_discover_tag(const struct GameState *state, int tag);

// Shop purchase of `item` (NULL: a Voucher, a Booster Pack or a reroll) for `price`.
void unlocks_bought(const struct GameState *state, const struct Item *item, int price);
void unlocks_voucher_bought(const struct GameState *state, int voucher);

void unlocks_hand_played(const struct GameState *state, bool smeared, bool pareidolia);     // played_hand is filled
void unlocks_hand_scored(const struct GameState *state, double chips);      // played cards have left the hand
void unlocks_discarded(const struct GameState *state, struct Card *const cards[], int count, bool straight_flush);

// `all_discards`: the round's full number of discards is left.
void unlocks_round_won(const struct GameState *state, bool all_discards);
void unlocks_interest(const struct GameState *state, bool capped);
void unlocks_hand_size(const struct GameState *state, int hand_size);
void unlocks_run_ended(const struct GameState *state, bool won);            // after profile_record_run
// The first run of a new profile plays the seed TUTORIAL, with a scripted Voucher, tags and first shop.
// common_events.lua and state_events.lua:1210-1279, without the lessons themselves (T-S2-218).
bool unlocks_tutorial_pending(const struct Profile *profile);                       // the next random run is that one
bool unlocks_tutorial_run(const struct GameState *state, const char *seed);         // still inside it
bool unlocks_tutorial_shop_seen(void);
int  unlocks_tutorial_booster_fee(const struct GameState *state, const char *seed);  // card.lua:377: its first shop
void unlocks_tutorial_update(const struct GameState *state);                         // once a frame during a run

// Up to 3 lines telling how a locked deck opens (back.lua:36-53); returns their number.
int unlocks_deck_hint(const struct Profile *profile, int deck, char lines[3][40]);
void unlocks_run_continued(const struct GameState *state);
