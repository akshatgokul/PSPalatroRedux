#pragma once

// core/balapool.h: the seeded draws of Balatro 1.0.1o-FULL, call for call.
// Pure logic over BalaState; the only other state is the key table in core/ljrng.
// Cards are BC_* ids (core/pool_data.h); bala_centers[id].key is the game's key string.

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "core/pool_data.h"

#define BALA_MAX_CARDS    1024  // playing cards in one run
#define BALA_MAX_SHOP     8
#define BALA_MAX_TAGS     128   // unspent tags; Anaglyph hands out one per ante
#define BALA_MAX_VOUCHERS (BALA_MAX_TAGS + 1)   // on sale: the regular one and one per Voucher Tag
#define BALA_MAX_PACK     5
#define BALA_POOL_MAX     80    // largest pool is 66
#define BALA_KEY_LEN      64
#define BALA_UNAVAILABLE  (-1)
#define BALA_NIL          (-1)  // "nil" for a rarity or a forced key

// The area argument of create_card: only cards of the shop and of packs roll stickers.
enum { BAREA_NONE, BAREA_SHOP, BAREA_PACK };

typedef enum { BED_NONE, BED_FOIL, BED_HOLO, BED_POLYCHROME, BED_NEGATIVE } BalaEdition;
typedef enum { BSEAL_NONE, BSEAL_GOLD, BSEAL_RED, BSEAL_BLUE, BSEAL_PURPLE } BalaSeal;

// The _type argument of create_card / get_current_pool.
typedef enum
{
    BTYPE_JOKER, BTYPE_TAROT, BTYPE_PLANET, BTYPE_TAROT_PLANET, BTYPE_SPECTRAL,
    BTYPE_ENHANCED, BTYPE_BASE, BTYPE_VOUCHER, BTYPE_TAG
} BalaType;

typedef struct
{
    int16_t center;     // BC_*
    int8_t  front;      // index into bala_cards, or -1
    uint8_t edition;    // BalaEdition
    uint8_t seal;       // BalaSeal
    uint8_t eternal, perishable, rental;
    int8_t  to_do_hand; // To Do List only: BalaHand, else -1
    int32_t sort_id;    // creation order; shuffles sort by it first
} BalaCard;

typedef struct { uint8_t tag; uint8_t triggered; } BalaTag;     // triggered: 0 held, 1 spent, BTAG_NOPE spent for nothing
#define BTAG_NOPE 2

typedef struct
{
    int     ante;
    int     win_ante;
    int     stake;
    int     back;                       // index into bala_backs

    // What get_current_pool reads.
    uint8_t used[BC_COUNT];             // G.GAME.used_jokers
    uint8_t owned[BC_COUNT];            // copies in the joker and consumable areas
    uint8_t used_vouchers[BC_COUNT];
    uint8_t banned[BC_COUNT];
    uint8_t banned_tags[BTAG_COUNT];
    uint8_t banned_bosses[BBL_COUNT];
    uint8_t locked[BC_COUNT];           // center.unlocked == false; all 0 = full profile
    uint8_t undiscovered[BC_COUNT];     // only the tag requirements read this
    bool    showman;                    // an undebuffed Showman is owned
    bool    gros_michel_extinct;
    int     hands_played[BHAND_COUNT];
    uint8_t hand_visible[BHAND_COUNT];

    double  joker_rate, tarot_rate, planet_rate, spectral_rate, playing_card_rate, edition_rate;
    bool    eternals_in_shop;           // stake >= 4
    bool    perishables_in_shop;        // stake >= 7
    bool    rentals_in_shop;            // stake >= 8
    bool    all_eternal;                // challenge modifier

    bool    tutorial_start;             // voucher, tag_small and tag_big are given: bala_start_run draws none

    // Blinds and tags.
    int     bosses_used[BBL_COUNT];
    int     boss;                       // BBL_*
    bool    boss_rerolled;
    int     tag_small, tag_big;         // BTAG_*
    BalaTag tags[BALA_MAX_TAGS];        // tags held
    int     tag_count;

    // Shop.
    bool     in_shop;
    int      shop_joker_max;
    BalaCard shop[BALA_MAX_SHOP];
    int      shop_count;
    int16_t  voucher;                   // current_round.voucher, or BC_NONE
    int16_t  shop_vouchers[BALA_MAX_VOUCHERS];
    int      shop_voucher_count;
    bool     first_shop_buffoon;        // the run's guaranteed Buffoon Pack was given
    int16_t  packs[2];                  // current_round.used_packs; BC_NONE = not rolled yet

    // G.playing_cards, and the deck area as indices into it (dealt from the end).
    BalaCard cards[BALA_MAX_CARDS];
    int      card_count;
    int16_t  deck[BALA_MAX_CARDS];
    int      deck_count;
    int32_t  next_sort_id;

    // Per-round picks; fronts are bala_cards indices, or -1 when there is no valid card.
    int      idol_front, mail_front, castle_front;
    char     ancient_suit;              // 'S','H','C','D'; 0 = none yet

    bool     overflow;                  // sticky, see bala_overflowed
} BalaState;

// True once a limit above was hit or the key table of core/ljrng filled up: something was lost
// and later draws may differ from the game. Sticky for the rest of the run. Never ignore it.
bool bala_overflowed(const BalaState *st);

// Writes "key\tseed" for every pseudoseed call. NULL turns it off.
void bala_set_trace(FILE *f);
#define balapool_set_trace bala_set_trace

// --- Run flow -------------------------------------------------------------
// init, then set bans or locks if any, then start.
void bala_init(BalaState *st, int back, int stake);
void bala_start_run(BalaState *st, const char *seed);
void bala_shuffle_deck(BalaState *st, const char *key); // key e.g. "nr3", "cashout3"
void bala_end_round(BalaState *st, bool boss_defeated); // a boss also raises the ante and draws the voucher
void bala_next_blind_tags(BalaState *st);               // cash-out after a boss, before the shop
void bala_next_boss(BalaState *st);                     // right after the tags
void bala_reroll_boss(BalaState *st);

// --- Shop -----------------------------------------------------------------
void bala_enter_shop(BalaState *st);
void bala_reroll_shop(BalaState *st);
void bala_leave_shop(BalaState *st);
BalaCard bala_take_shop_card(BalaState *st, int slot);  // buy: ownership or deck is updated
void bala_redeem_voucher(BalaState *st, int center);
int  bala_add_voucher_tag(BalaState *st);               // Voucher Tag: one more voucher on sale
// add_tag: unspent Double Tags are spent here, each adding one more copy of any other tag.
// Tags no draw reads (Economy, Orbital, D6, ...) stay in st->tags until the caller sets `triggered`.
void bala_add_tag(BalaState *st, int tag);

// --- Packs ----------------------------------------------------------------
// Fills out[BALA_MAX_PACK], returns the size. The choose count is bala_centers[pack].choose.
// Afterwards call bala_card_taken or bala_card_removed for each card.
int  bala_open_pack(BalaState *st, int pack, BalaCard *out);

// --- Ownership (used_jokers bookkeeping of Card:set_ability / Card:remove) --
void bala_card_taken(BalaState *st, const BalaCard *card);
void bala_card_released(BalaState *st, int center);     // sold, used or destroyed
void bala_card_removed(BalaState *st, int center);      // discarded without being owned

// --- Single draws ---------------------------------------------------------
int  bala_get_current_pool(BalaState *st, BalaType type, double rarity, bool legendary, const char *append,
                           int16_t *pool, char *pool_key);
BalaEdition bala_poll_edition(const BalaState *st, const char *key, double mod, bool no_neg, bool guaranteed);
BalaCard bala_create_card(BalaState *st, BalaType type, int area, bool legendary, double rarity,
                          bool soulable, int forced, const char *append);
BalaCard bala_create_card_for_shop(BalaState *st);
int  bala_get_pack(BalaState *st, const char *key, int kind); // kind BalaPackKind, or -1 for any
int  bala_get_new_boss(BalaState *st);
int  bala_get_next_tag_key(BalaState *st, const char *append);
int  bala_get_next_voucher_key(BalaState *st, bool from_tag);
int  bala_roll_visible_hand(const BalaState *st, const char *key);  // "orbital", "to_do"
