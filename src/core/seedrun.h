#pragma once

// core/seedrun.h: the bridge between the port's GameState and the real game's seeded draws (core/balapool).
// Every run-flow roll goes through here. What the draws depend on (cards owned, vouchers, tags, deck...)
// is read from the GameState right before each draw, so the game only has to keep its own state right.
// This file must not be compiled with -Ofast (see PARITY_CFLAGS in the Makefile).

#include "state.h"
#include "ljrng.h"
#include "balapool.h"

#define SEEDRUN_ORBITAL_SLOTS 8     // antes remembered; vouchers can only take a run back by two

// What the draws need and GameState does not have. Saved with the run.
struct SeedRun
{
    int8_t  ante_offset;                    // 1 from beating a boss until the port raises its own ante after the shop
    bool    round_open;                     // a blind is being played: its end has not been handled yet
    uint8_t bosses_used[BBL_COUNT];
    int32_t next_sort_id;
    int32_t card_sort_id[MAX_CARDS];        // by all_cards index; 0 = a new card, numbered before the next draw
    int32_t shop_sort_id[MAX_ITEM_TYPES];   // cards on sale and in the open pack keep their number when taken
    int32_t pack_sort_id[MAX_ITEM_TYPES];
    int16_t deck[MAX_CARDS];                // order of the deck as all_cards indices, dealt from the end
    int16_t deck_count;
    int8_t  idol_front, mail_front, castle_front;   // this round's targets: bala_cards index, or -1
    char    ancient_suit;                           // 'S','H','C','D'
    bool    first_shop_buffoon;                     // the run's guaranteed Buffoon Pack was given
    int8_t  idol_rank, mail_rank;                   // what is tested: an all-Stone deck shows the Ace but keeps the last rank
    struct { int16_t ante; uint8_t hand[2]; } orbital[SEEDRUN_ORBITAL_SLOTS];   // GAME_POKER_HAND_* for Small, Big
};

extern struct SeedRun g_seedrun;

// Starts the run `seed` once the deck, stake or challenge has been applied to `state`:
// builds the deck and draws the boss, voucher, tags, deck order and round targets.
void seedrun_start(struct GameState *state, const char *seed);

#define SEEDRUN_SEED_LEN 8

// The Legendary Joker the first Soul of `seed` gives (misc_functions.lua:248 get_first_legendary): JOKER_TYPE_*.
int  seedrun_first_legendary(const char *seed);
// A seed for an unseeded run (misc_functions.lua:219 generate_starting_seed). On Gold Stake, while only some
// Legendaries have a Gold Stake win, it tries again until the first Legendary is one without.
// `joker_stake_won` is Profile.joker_stake_won. The game derives `entropy` from the cursor position and hover time,
// so there is no sequence to match; the caller passes any changing number. Reseeds math.random, as in the game.
void seedrun_random_seed(double entropy, int stake, const uint8_t *joker_stake_won, char out[SEEDRUN_SEED_LEN + 1]);

// The real game's view of `state`, rebuilt by every call. Draws that create cards must use
// seedrun_create_item instead of calling balapool on it, or the sort ids are lost.
BalaState *seedrun_state(const struct GameState *state);

// True once a limit of balapool or of the key table was hit: later draws may differ from the game.
bool seedrun_overflowed(void);

// --- Blinds and rounds ---
int  seedrun_get_new_boss(struct GameState *state);         // GAME_BLIND_*
void seedrun_roll_blind_tags(struct GameState *state);      // both skip tags of a new ante
void seedrun_enter_blind_select(struct GameState *state);   // the Orbital Tag hands, rolled once per ante
void seedrun_end_round(struct GameState *state);            // blind beaten: next voucher (boss) and round targets
bool seedrun_shown_before(const struct GameState *state, const struct Card *a, const struct Card *b);    // in a sorted hand
void seedrun_shuffle(struct GameState *state, const char *key);     // key without the ante: "nr", "cashout"
void seedrun_deal(const struct GameState *state, struct CardReferences *deck);  // the deck in its current order
void seedrun_return_hand(const struct GameState *state);    // a pack closed: its hand goes under the deck

// --- Shop and packs ---
int  seedrun_next_voucher(const struct GameState *state, bool from_tag);    // VOUCHER_*; Blank when all are owned
bool seedrun_shop_item(struct GameState *state, int slot);  // spends Rare/Uncommon/edition tags
void seedrun_shop_pack(struct GameState *state, int slot);
void seedrun_open_pack(struct GameState *state);            // fills booster_items for opened_booster
// create_card(type, area, legendary, rarity, nil, soulable, forced, append). Jokers still need game_init_joker.
void seedrun_create_item(const struct GameState *state, BalaType type, bool legendary, double rarity,
                         bool soulable, int forced, const char *append, struct Item *item);

// --- Cards ---
// Jokers and consumables carry their sort_id. Playing cards have it in g_seedrun.card_sort_id.
int  seedrun_new_sort_id(void);
void seedrun_number_cards(const struct GameState *state);   // gives new playing cards their sort_id
// A cleared card at the end of all_cards or, once that is full, in the slot of a destroyed card other than `keep`.
// NULL when every slot is a live card.
struct Card *seedrun_new_card(struct GameState *state, const struct Card *keep);
void seedrun_card_from_shop(int card_index, int slot);
void seedrun_card_from_pack(int card_index, int slot);
void seedrun_set_round_target(struct Joker *joker);         // Ancient Joker, The Idol, Mail-In Rebate, Castle
int  seedrun_visible_hand(const struct GameState *state, const char *key);  // "orbital", "to_do" -> GAME_POKER_HAND_*

// --- Ids of the real game ---
int  seedrun_item_center(enum ItemType type, int subtype);  // BC_* of a joker, tarot, planet or spectral
int  seedrun_voucher_center(int voucher);
int  seedrun_pack_center(int type, int size, int image);
int  seedrun_tag_id(int tag);
int  seedrun_boss_id(int blind);                            // BBL_*, or -1 for Small and Big
int  seedrun_deck_center(int deck);
int  seedrun_hand_id(int poker_hand);
int  seedrun_card_front(const struct Card *card);           // index into bala_cards
BalaCard seedrun_item_card(const struct Item *item);        // center, front, edition, seal, eternal, to_do_hand
