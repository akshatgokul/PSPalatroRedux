#pragma once

// core/jokers.h — pure joker trigger conditions, Blueprint/Brainstorm copy
// resolution, and self-contained joker mutations (vanilla card.lua
// calculate_joker), shared by the scoring state machine and host tests.

#include "state.h"
#include "hands.h"

// ---------- Blueprint / Brainstorm compatibility & chain resolution ----------

// Vanilla P_CENTERS[key].blueprint_compat (false for the 29 incompatible
// passive/end-of-round/economy jokers, true for all others incl. BP/BS).
bool joker_is_blueprint_compatible(int joker_type);

// Resolve the effective target slot index for `jokers[index]`:
// - Out of range or debuffed -> -1.
// - Non-copier -> `index`.
// - Blueprint (+1) / Brainstorm (0) -> follows chain with cycle detection.
//   Returns -1 if chain loops, falls off the edge, hits a debuffed joker, or
//   lands on a joker with blueprint_compat == false.
int joker_resolve_copy_index(const struct Joker jokers[], int count, int index);

// True if `jokers[index]` is Blueprint or Brainstorm and resolves to a
// compatible, non-debuffed target (for UI compatibility indicators).
bool joker_is_copy_compatible(const struct Joker jokers[], int count, int index);

// ---------- Shop pool gates (vanilla get_current_pool) ----------

// True when `type` can be rolled for the shop / a Buffoon pack. Steel, Stone, Glass, Golden Ticket
// and Lucky Cat need a card with their enhancement in the full deck (checked live, so destroying
// the last one closes the gate again); Cavendish needs `gros_michel_extinct`, Gros Michel needs
// it unset. Everything else is always in the pool.
bool joker_in_shop_pool(const struct GameState *state, int joker_type, bool gros_michel_extinct);

// Number of cards in the full deck with `enhancement` (Steel Joker, Stone Joker).
int joker_count_enhanced(const struct CardReferences *deck, int enhancement);

// ---------- Seeded draws (core/ljrng.h; keys and order of 1.0.1o) ----------
//
// pseudorandom_element sorts its candidates by sort_id (creation order) before picking.
// Playing cards: g_seedrun.card_sort_id. Jokers and consumables: their sort_id field.

// pseudorandom(key) < G.GAME.probabilities.normal / odds. `oops_count` = active Oops! All 6s.
bool joker_chance(const char *key, int oops_count, double odds);

// pseudorandom_element over the jokers in `slots`: the slot picked.
int joker_pick_slot(const char *key, const struct Jokers *jokers, const int slots[], int count);

// The cards of `refs` in sort_id order. Returns how many.
int joker_sorted_cards(const struct GameState *state, const struct CardReferences *refs, struct Card *out[MAX_CARDS]);

// pseudorandom_element(G.P_CARDS, pseudoseed(key)): sets rank and suit.
void joker_draw_front(const char *key, struct Card *card);

// G.GAME.round_resets.ante: the port raises `ante` only after the shop that follows a Boss Blind.
int joker_run_ante(const struct GameState *state);

// create_card(set, ..., append) for a Tarot, Planet or Spectral outside shop and packs.
// `in_use`: type of the same set that is being used right now (it still blocks its own copy), or -1.
int joker_draw_consumable(const struct GameState *state, enum ItemType set, const char *append, int in_use);

// create_card('Joker', ..., append): type, edition and To Do List hand (param1).
// `rarity` is JOKER_RARITY_*, or -1 to roll it. The caller adds it with game_add_joker().
struct Joker joker_draw_new(const struct GameState *state, int rarity, const char *append);

// To Do List: a visible poker hand other than `exclude` (GAME_POKER_HAND_NONE = any).
int joker_draw_to_do(const struct GameState *state, int exclude);

// Madness: the slot to destroy, or -1.
int joker_madness_pick(const struct Jokers *jokers, int self, const bool sliced[]);    // `sliced` (may be NULL): already destroyed

// card.lua:568, 640: a Joker that joins (+1), leaves (-1), or is debuffed or cured changes the discards left at once
void joker_on_deck_change(struct GameState *state, const struct Joker *joker, int sign);
void joker_set_debuffed(struct GameState *state, struct Joker *joker, bool debuffed);

// Hand size the Joker gives, 0 while it is debuffed
int joker_hand_size_bonus(const struct Joker *joker);

// ---------- Suit / hand / scoring predicates ----------

// Card:is_suit with flush_calc = true (Stone never matches, Wild always does,
// Smeared Joker merges Hearts/Diamonds and Spades/Clubs).
bool joker_card_is_suit(const struct Card *card, int suit, bool smeared);

// Card:is_face (Pareidolia treats all cards as face; Stone otherwise never is).
bool joker_card_is_face(const struct Card *card, bool pareidolia);

// Blackboard: X3 if every card held in hand is a Spade or Club (empty hand counts)
bool joker_blackboard_active(struct Card *const held[], int held_count, bool smeared);

// Flower Pot: X3 if the scoring hand contains a Diamond, Club, Heart and Spade
bool joker_flower_pot_active(struct Card *const scoring[], int scoring_count, bool smeared);

// Seeing Double: X2 if the scoring hand has a Club and a card of any other suit
bool joker_seeing_double_active(struct Card *const scoring[], int scoring_count, bool smeared);

// Bootstraps: +2 Mult for every $5 you have
int joker_bootstraps_mult(int dollars);

// card.lua:404 set_ability: the new ability table forgets The Pillar's and Double or Nothing's marks
void card_set_enhancement(struct Card *card, int enhancement);

// Joker Stencil: empty Joker slots plus every Stencil (card.lua:4231); it scores above 1
int joker_stencil_mult(const struct GameState *state);

// ---------- Remaining 22 enabled jokers (vanilla card.lua) ----------

// Astronomer: all Planet cards and Celestial packs in the shop are free ($0).
int joker_astronomer_planet_price(int base_price, bool has_astronomer);
int joker_astronomer_booster_price(int booster_type, int base_price, bool has_astronomer);

// Baseball Card: Uncommon jokers each give X1.5 Mult (per active Baseball Card
// or Blueprint/Brainstorm copying one, excluding self).
int joker_baseball_card_triggers(const struct Joker jokers[], int count, int target_index, int target_rarity);

// Burnt Joker: upgrade level of first discarded poker hand each round
// (not triggered by The Hook's forced discards).
bool joker_burnt_joker_triggers(int discards_used_before, bool is_hook_discard);

// Card Sharp: X3 Mult if played poker hand has already been played this round.
bool joker_card_sharp_active(int played_this_round);

// Consumable slot usage: Negative consumables (Perkeo) do not occupy slots.
int joker_consumable_occupied_slots(const struct Consumables *consumables);

// Cartomancer: create a Tarot card when Blind is selected (must have room).
bool joker_cartomancer_can_create(const struct Consumables *consumables, int consumable_slots);

// Certificate: when round begins, add a random playing card with a random seal
// (25% each: Red, Blue, Gold, Purple) to hand and full_deck.
int joker_certificate_pick_seal(void);
bool joker_certificate_create_card(struct GameState *state);

// Chicot: disables effect of every Boss Blind (on blind start or on acquire).
bool joker_chicot_should_disable_boss(bool is_boss, bool already_disabled);

// Diet Cola: sell this card to create a free Double Tag.
void joker_diet_cola_on_sell(struct GameState *state);

// Egg: gains $3 of sell value at end of round.
void joker_egg_end_of_round(struct Joker *egg);

// Flash Card: +2 Mult per reroll in the shop.
void joker_flash_card_on_reroll(struct Joker *joker);

// Gift Card: add $1 of sell value to every Joker and Consumable at end of round.
void joker_gift_card_end_of_round(struct Jokers *jokers, struct Consumables *consumables);

// Hallucination: 1 in 2 chance to create a Tarot when any Booster Pack opens.
bool joker_hallucination_can_create(const struct Consumables *consumables, int consumable_slots);

// Luchador: sell this card to disable the current Boss Blind.
bool joker_luchador_should_disable_boss(int stage, bool is_boss, bool already_disabled);

// Matador: earn $8 if played hand triggers the Boss Blind ability.
int joker_matador_dollars(bool blind_triggered);

// Mr. Bones: prevents death if chips scored are at least 25% of required chips.
bool joker_mr_bones_saves(double score, double blind_score);

// Perkeo: creates a Negative copy of 1 random consumable at the end of shop.
bool joker_perkeo_duplicate_consumable(struct Consumables *consumables);

// X-mult of a Joker that stores it x100 in param1, added up in doubles as the game does (1.6 + 0.2 is not 1.8)
double joker_x_mult(const struct Joker *joker);

// Ramen: X2 Mult, loses X0.01 Mult per card discarded; returns true if eaten (<= X1).
bool joker_ramen_on_discard(struct Joker *joker, int cards_discarded);

// Reserved Parking: each undebuffed face card held in hand has a 1 in 2 chance for $1.
bool joker_reserved_parking_eligible(const struct Card *card, bool pareidolia);

// Showman: Joker, Tarot, Planet, and Spectral cards may appear multiple times.
bool joker_showman_allows_duplicates(const struct Joker jokers[], int count);

// Sixth Sense: if first hand of round is a single 6, destroy it and create a Spectral.
bool joker_sixth_sense_triggers(int hands_played_in_round, struct Card *const played[], int played_count);

// Trading Card: if first discard of round has only 1 card, destroy it and earn $3.
bool joker_trading_card_triggers(int discards_used_before, int discarded_count);

// Turtle Bean: +5 hand size, reduces by 1 every round; returns true if eaten (<= 0).
bool joker_turtle_bean_end_of_round(struct Joker *joker);

// ---------- Scaling jokers (round 2) ----------
//
// Counters live in the Joker: X-mult values are x100 in param1 and start at 100 (X1); Runner,
// Square Joker, Wee Joker and Castle keep their current chips in param1; Loyalty Card keeps
// "hands remaining" in param1; param2 is Yorick's discard countdown and Castle's suit.
// Each hook returns true when the joker changed (the caller pops it). They are meant for the real
// jokers[] slots only: Blueprint/Brainstorm copies never grow (vanilla `not context.blueprint`).

// Before the hand scores (vanilla context.before): Vampire strips every Enhancement from the played
// cards (+X0.1 each), Obelisk (+X0.2, or reset when `hand` is strictly the most played), Runner
// (+10 chips on a Straight), Square Joker (+4 chips on exactly 4 cards). `hands_played` already
// counts the hand being played.
bool joker_on_hand_before(struct Joker *joker, struct Card *const played[], int played_count,
                          bool has_straight, const int hands_played[], int hand);

// Every hand played, scoring or not: advances Loyalty Card (5 -> 4 ... 0 -> 5). The hand is a
// "6th hand" when joker_loyalty_active(remaining) is true after the advance (X4 Mult).
void joker_loyalty_on_hand_played(struct Joker *joker);
bool joker_loyalty_active(int remaining);

// Each time a played card scores (retriggers included): Wee Joker +8 chips per 2.
bool joker_on_card_scored(struct Joker *joker, const struct Card *card);

// Each discarded card (also The Hook's): Castle +3 chips per card of its suit, Hit the Road +X0.5
// per Jack, Yorick +X1 per 23 cards.
bool joker_on_card_discarded(struct Joker *joker, const struct Card *card, bool smeared);

// Constellation: +X0.1 per Planet card used. Campfire: +X0.25 per card sold.
bool joker_on_planet_used(struct Joker *joker);
bool joker_on_card_sold(struct Joker *joker);

// Hologram: +X0.25 per playing card added to the deck.
bool joker_on_playing_cards_added(struct Joker *joker, int count);

// Playing cards destroyed: Caino +X1 per face card, Glass Joker +X0.75 per Glass Card.
bool joker_on_cards_destroyed(struct Joker *joker, int faces, int glass);

// A round was won: Campfire resets after a Boss Blind, Hit the Road resets every round.
bool joker_on_round_won(struct Joker *joker, bool boss_defeated);

// Erosion: +4 Mult per card the full deck is below its starting size.
int joker_erosion_mult(int starting_deck_size, int deck_count);

// ---------- Invisible Joker, Fortune Teller, Mail-In Rebate (1.0.1o) ----------

// Invisible Joker (game.lua:512, card.lua:2299-2322, 2862-2872):
// After 3 rounds, sell this card to Duplicate a random other Joker (strips Negative,
// resets copied Invisible Joker's round counter to 0).
#define INVISIBLE_JOKER_ROUNDS 2
bool joker_invisible_end_of_round(struct Joker *joker);
bool joker_invisible_on_sell(struct Jokers *jokers, int self_index, int max_slots);

// Fortune Teller (game.lua:457, card.lua:3947-3954):
// +1 Mult per Tarot card used this run.
int joker_fortune_teller_mult(int tarots_used);

// Cloud 9: $1 per 9 in the full deck (card.lua:1661,4192). Satellite: $1 per different Planet card used this run
// (card.lua:1667), a bit per PLANET_TYPE_*. Driver's License: X3 with 16+ enhanced cards (card.lua:3943).
int joker_cloud_9_dollars(const struct CardReferences *full_deck);
int joker_satellite_dollars(uint16_t planets_used);
bool joker_drivers_license_active(const struct CardReferences *full_deck);

// Mail-In Rebate (game.lua:454, card.lua:2738-2747):
// Earn $3 for each discarded card of the current target rank (rank changes every round).
int joker_mail_in_rebate_dollars(const struct Card *card, int target_rank);
