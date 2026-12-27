#include "unlocks.h"

#include "blinds.h"
#include "decks.h"
#include "jokers.h"
#include "seedrun.h"
#include "stakes.h"
#include "vouchers.h"

static struct Profile *s_profile;

// game.lua: unlock_condition of each center that starts locked
static const struct { int16_t center; uint8_t counter; uint16_t amount; } CAREER[] =
{
    { BC_J_MR_BONES, PROFILE_LOSSES, 5 },
    { BC_J_ACROBAT, PROFILE_HANDS_PLAYED, 200 },
    { BC_J_SOCK_AND_BUSKIN, PROFILE_FACES_PLAYED, 300 },
    { BC_J_SWASHBUCKLER, PROFILE_JOKERS_SOLD, 20 },
    { BC_J_BURNT, PROFILE_CARDS_SOLD, 50 },
    { BC_V_OVERSTOCK_PLUS, PROFILE_SHOP_DOLLARS, 2500 },
    { BC_V_REROLL_GLUT, PROFILE_REROLLS, 100 },
    { BC_V_OMEN_GLOBE, PROFILE_TAROT_PACKS, 25 },
    { BC_V_OBSERVATORY, PROFILE_PLANET_PACKS, 25 },
    { BC_V_NACHO_TONG, PROFILE_CARDS_PLAYED, 2500 },
    { BC_V_RECYCLOMANCY, PROFILE_CARDS_DISCARDED, 2500 },
    { BC_V_TAROT_TYCOON, PROFILE_TAROTS_BOUGHT, 50 },
    { BC_V_PLANET_TYCOON, PROFILE_PLANETS_BOUGHT, 50 },
    { BC_V_ILLUSION, PROFILE_CARDS_BOUGHT, 20 },
};

enum DeckRule { DECK_OPEN, DECK_DISCOVER, DECK_WIN_DECK, DECK_WIN_STAKE };
static const struct { uint8_t rule, value; } DECKS[DECK_TYPE_COUNT] =
{
    [DECK_RED] = { DECK_OPEN, 0 },
    [DECK_BLUE] = { DECK_DISCOVER, 20 },
    [DECK_YELLOW] = { DECK_DISCOVER, 50 },
    [DECK_GREEN] = { DECK_DISCOVER, 75 },
    [DECK_BLACK] = { DECK_DISCOVER, 100 },
    [DECK_MAGIC] = { DECK_WIN_DECK, DECK_RED },
    [DECK_NEBULA] = { DECK_WIN_DECK, DECK_BLUE },
    [DECK_GHOST] = { DECK_WIN_DECK, DECK_YELLOW },
    [DECK_ABANDONED] = { DECK_WIN_DECK, DECK_GREEN },
    [DECK_CHECKERED] = { DECK_WIN_DECK, DECK_BLACK },
    [DECK_ZODIAC] = { DECK_WIN_STAKE, STAKE_RED },
    [DECK_PAINTED] = { DECK_WIN_STAKE, STAKE_GREEN },
    [DECK_ANAGLYPH] = { DECK_WIN_STAKE, STAKE_BLACK },
    [DECK_PLASMA] = { DECK_WIN_STAKE, STAKE_BLUE },
    [DECK_ERRATIC] = { DECK_WIN_STAKE, STAKE_ORANGE },
};

#define COUNT_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))

void unlocks_set_profile(struct Profile *profile) { s_profile = profile; }

static bool recording(const struct GameState *state)
{
    return s_profile != NULL && !state->seeded && state->challenge < 0;
}

// Returns false when it was already set
static bool set_bit(uint8_t *bits, int i)
{
    if (bits[i / 8] >> (i % 8) & 1) return false;
    bits[i / 8] |= (uint8_t)(1u << (i % 8));
    return true;
}

static int count_bits(uint32_t bits)
{
    int n = 0;
    for (; bits != 0; bits &= bits - 1) n++;
    return n;
}

static void unlock(struct Profile *p, int center);

// misc_functions.lua:1395: every discovery looks at the collection again
static void check_collection(struct Profile *p)
{
    int total = count_bits(p->tags_discovered) + count_bits(p->blinds_discovered), tarots = 0, planets = 0;
    for (int i = 0; i < BC_COUNT; i++)
    {
        int set = bala_centers[i].set;
        if (set == BSET_DEFAULT || set == BSET_ENHANCED || i == BC_B_CHALLENGE || !profile_is_discovered(p, i)) continue;
        total++;
        tarots += set == BSET_TAROT;
        planets += set == BSET_PLANET;
    }
    if (tarots >= 22) unlock(p, BC_J_CARTOMANCER);
    if (planets >= 12) unlock(p, BC_J_ASTRONOMER);
    for (int i = 0; i < DECK_TYPE_COUNT; i++)
        if (DECKS[i].rule == DECK_DISCOVER && total >= DECKS[i].value) unlock(p, seedrun_deck_center(i));
}

static void discover(struct Profile *p, int center)
{
    if (center >= 0 && set_bit(p->discovered, center)) check_collection(p);
}

static void unlock(struct Profile *p, int center)
{
    if (set_bit(p->unlocked, center) && bala_centers[center].set == BSET_BACK) discover(p, center);
}

void unlocks_check_career(struct Profile *profile)
{
    for (int i = 0; i < COUNT_OF(CAREER); i++)
        if (profile->counters[CAREER[i].counter] >= CAREER[i].amount) unlock(profile, CAREER[i].center);
    if (count_bits(profile->blinds_discovered) >= 25) unlock(profile, BC_V_RETCON);
    if (profile->tutorial & PROFILE_TUTORIAL_BIG_BLIND) profile->tutorial |= PROFILE_TUTORIAL_DONE;     // game.lua:1531
}

static void check_deck(struct Profile *p, const struct CardReferences *deck)
{
    static const struct { int16_t center; uint8_t suit; } SUITS[] =
    {
        { BC_J_ROUGH_GEM, CARD_SUIT_DIAMONDS }, { BC_J_BLOODSTONE, CARD_SUIT_HEARTS },
        { BC_J_ARROWHEAD, CARD_SUIT_SPADES }, { BC_J_ONYX_AGATE, CARD_SUIT_CLUBS },
    };
    int suits[4] = { 0 }, kinds[CARD_ENHANCEMENT_COUNT] = { 0 };
    for (int i = 0; i < deck->card_count; i++)
    {
        const struct Card *card = deck->cards[i];
        suits[card->suit]++;
        kinds[card->enhancement]++;
        if (card->enhancement == CARD_ENHANCEMENT_GOLD && card->seal == CARD_SEAL_GOLD) unlock(p, BC_J_CERTIFICATE);
    }
    for (int i = 0; i < 4; i++) if (suits[SUITS[i].suit] >= 30) unlock(p, SUITS[i].center);
    if (kinds[CARD_ENHANCEMENT_WILD] >= 3) unlock(p, BC_J_SMEARED);
    if (kinds[CARD_ENHANCEMENT_GLASS] >= 5) unlock(p, BC_J_GLASS);
    if (deck->card_count - kinds[CARD_ENHANCEMENT_NONE] >= 16) unlock(p, BC_J_DRIVERS_LICENSE);
}

void unlocks_check_run(const struct GameState *state)
{
    static const int16_t EDITIONS[CARD_EDITION_COUNT] = { BC_E_BASE, BC_E_FOIL, BC_E_HOLO, BC_E_POLYCHROME, BC_E_NEGATIVE };
    if (!recording(state)) return;
    struct Profile *p = s_profile;

    int editions[CARD_EDITION_COUNT] = { 0 };
    for (int i = 0; i < state->jokers.joker_count; i++)
    {
        const struct Joker *joker = &state->jokers.jokers[i];
        discover(p, seedrun_item_center(ITEM_TYPE_JOKER, joker->type));
        discover(p, EDITIONS[joker->edition]);
        editions[joker->edition]++;
    }
    if (editions[CARD_EDITION_POLYCHROME] >= 2) unlock(p, BC_J_BOOTSTRAPS);
    if (state->jokers.joker_count - editions[CARD_EDITION_BASE] >= 5) unlock(p, BC_V_GLOW_UP);

    for (int i = 0; i < state->consumables.item_count; i++)
    {
        const struct ConsumableItem *item = &state->consumables.items[i];
        bool tarot = item->type == ITEM_TYPE_TAROT, planet = item->type == ITEM_TYPE_PLANET;
        discover(p, seedrun_item_center(item->type, tarot ? item->tarot.type : planet ? item->planet.type : item->spectral.type));
        discover(p, EDITIONS[tarot ? item->tarot.edition : planet ? item->planet.edition : item->spectral.edition]);
    }

    check_deck(p, &state->full_deck);
    if (state->wealth >= 400) unlock(p, BC_J_SATELLITE);

    int vouchers = 0;
    for (int i = 0; i < VOUCHER_TYPE_COUNT; i++) vouchers += state->vouchers_owned[i];
    if (vouchers >= 10) unlock(p, BC_V_LIQUIDATION);

    switch (state->ante + g_seedrun.ante_offset)
    {
        case 4:  unlock(p, BC_J_RING_MASTER); break;
        case 8:  unlock(p, BC_J_FLOWER_POT); break;
        case 12: unlock(p, BC_V_PETROGLYPH); break;
    }
}

void unlocks_fill_pools(BalaState *st)
{
    if (s_profile == NULL) return;
    for (int i = 0; i < BC_COUNT; i++)
    {
        st->locked[i] = !profile_is_unlocked(s_profile, i);
        st->undiscovered[i] = !profile_is_discovered(s_profile, i);
    }
}

void unlocks_count(const struct GameState *state, enum ProfileCounter counter, int amount)
{
    if (recording(state)) s_profile->counters[counter] += (uint32_t)MAX(amount, 0);
}

void unlocks_discover(const struct GameState *state, int center)
{
    if (recording(state)) discover(s_profile, center);
}

void unlocks_discover_tag(const struct GameState *state, int tag)
{
    if (!recording(state) || (s_profile->tags_discovered >> tag & 1)) return;
    s_profile->tags_discovered |= 1u << tag;
    check_collection(s_profile);
}

void unlocks_bought(const struct GameState *state, const struct Item *item, int price)
{
    unlocks_count(state, PROFILE_SHOP_DOLLARS, price);
    if (item == NULL) return;
    if (item->type == ITEM_TYPE_TAROT) unlocks_count(state, PROFILE_TAROTS_BOUGHT, 1);
    if (item->type == ITEM_TYPE_PLANET) unlocks_count(state, PROFILE_PLANETS_BOUGHT, 1);
    if (item->type == ITEM_TYPE_CARD) unlocks_count(state, PROFILE_CARDS_BOUGHT, 1);
}

void unlocks_voucher_bought(const struct GameState *state, int voucher)
{
    if (!recording(state)) return;
    discover(s_profile, seedrun_voucher_center(voucher));
    if (voucher == VOUCHER_BLANK && ++s_profile->counters[PROFILE_BLANK_REDEEMS] >= 10) unlock(s_profile, BC_V_ANTIMATTER);
}

void unlocks_hand_played(const struct GameState *state, bool smeared, bool pareidolia)
{
    if (!recording(state)) return;
    int gold = 0, club_sevens = 0;
    for (int i = 0; i < state->played_hand.card_count; i++)
    {
        const struct Card *card = state->played_hand.cards[i];
        gold += card->enhancement == CARD_ENHANCEMENT_GOLD;
        if (card->debuffed) continue;
        unlocks_count(state, PROFILE_FACES_PLAYED, joker_card_is_face(card, pareidolia));
        club_sevens += card->rank == CARD_RANK_7 && joker_card_is_suit(card, CARD_SUIT_CLUBS, smeared);
    }
    unlocks_count(state, PROFILE_HANDS_PLAYED, 1);
    unlocks_count(state, PROFILE_CARDS_PLAYED, state->played_hand.card_count);
    if (gold >= 5) unlock(s_profile, BC_J_TICKET);
    if (club_sevens >= 4) unlock(s_profile, BC_J_SEEING_DOUBLE);
}

static bool any_heart(struct Card *const cards[], int count)
{
    for (int i = 0; i < count; i++)
        if (cards[i]->suit == CARD_SUIT_HEARTS && cards[i]->enhancement != CARD_ENHANCEMENT_STONE) return true;
    return false;
}

void unlocks_hand_scored(const struct GameState *state, double chips)
{
    if (!recording(state)) return;
    chips = floor(chips);
    if (chips >= 1e4) unlock(s_profile, BC_J_OOPS);
    if (chips >= 1e6) unlock(s_profile, BC_J_IDOL);
    if (chips >= 1e8) unlock(s_profile, BC_J_STUNTMAN);
    if (!any_heart(state->current_deck.cards, state->current_deck.card_count) &&
        !any_heart(state->hand.cards, state->hand.card_count)) unlock(s_profile, BC_J_SHOOT_THE_MOON);
}

void unlocks_discarded(const struct GameState *state, struct Card *const cards[], int count, bool straight_flush)
{
    if (!recording(state)) return;
    int jacks = 0, low = 0;
    for (int i = 0; i < count; i++)
    {
        bool stone = cards[i]->enhancement == CARD_ENHANCEMENT_STONE;
        jacks += !stone && cards[i]->rank == CARD_RANK_JACK;
        low += stone || cards[i]->rank < CARD_RANK_10;
    }
    unlocks_count(state, PROFILE_CARDS_DISCARDED, count);
    if (jacks >= 5) unlock(s_profile, BC_J_HIT_THE_ROAD);
    if (straight_flush && low == 0) unlock(s_profile, BC_J_BRAINSTORM);
}

void unlocks_round_won(const struct GameState *state, bool all_discards)
{
    if (!recording(state)) return;
    struct Profile *p = s_profile;
    uint32_t blind = 1u << blind_current_type(state);
    if (!(p->blinds_discovered & blind))
    {
        p->blinds_discovered |= blind;
        check_collection(p);
    }

    uint32_t *streak = &p->counters[PROFILE_ONE_HAND_STREAK];
    *streak = state->hands_played_in_round == 1 ? *streak + 1 : 0;
    if (*streak >= 5) unlock(p, BC_J_TROUBADOUR);
    if (state->blind <= GAME_BLIND_LARGE) return;
    if (state->hands_played_in_round == 1 && all_discards) unlock(p, BC_J_MATADOR);
    if (state->last_hand_played == GAME_POKER_HAND_HIGH_CARD) unlock(p, BC_J_HANGING_CHAD);
}

void unlocks_interest(const struct GameState *state, bool capped)
{
    if (!recording(state)) return;
    uint32_t *streak = &s_profile->counters[PROFILE_INTEREST_STREAK];
    *streak = capped ? *streak + 1 : 0;
    if (*streak >= 10) unlock(s_profile, BC_V_MONEY_TREE);
}

void unlocks_hand_size(const struct GameState *state, int hand_size)
{
    if (recording(state) && hand_size <= 5) unlock(s_profile, BC_V_PALETTE);
}

void unlocks_run_ended(const struct GameState *state, bool won)
{
    if (!recording(state)) return;
    struct Profile *p = s_profile;
    if (!won)
    {
        if (state->ante <= BALA_WIN_ANTE) p->counters[PROFILE_LOSSES]++;      // game.lua:3586
        return;
    }

    static const struct { int16_t center; uint8_t hand; } NEVER_PLAYED[] =
    {
        { BC_J_DUO, GAME_POKER_HAND_PAIR }, { BC_J_TRIO, GAME_POKER_HAND_THREE_OF_A_KIND },
        { BC_J_FAMILY, GAME_POKER_HAND_FOUR_OF_A_KIND }, { BC_J_ORDER, GAME_POKER_HAND_STRAIGHT },
        { BC_J_TRIBE, GAME_POKER_HAND_FLUSH },
    };
    for (int i = 0; i < COUNT_OF(NEVER_PLAYED); i++)
        if (state->stats.poker_hands_played[NEVER_PLAYED[i].hand] == 0) unlock(p, NEVER_PLAYED[i].center);
    if (state->max_jokers <= 4) unlock(p, BC_J_INVISIBLE);
    unlock(p, BC_J_BLUEPRINT);
    int best = 0;
    for (int i = 0; i < DECK_TYPE_COUNT; i++) best = MAX(best, p->deck_stake_won[i]);
    for (int i = 0; i < DECK_TYPE_COUNT; i++)
        if ((DECKS[i].rule == DECK_WIN_DECK && p->deck_stake_won[DECKS[i].value] > 0) ||
            (DECKS[i].rule == DECK_WIN_STAKE && best > DECKS[i].value)) unlock(p, seedrun_deck_center(i));
    if (state->round <= 18) unlock(p, BC_J_WEE);
    if (state->round <= 12) unlock(p, BC_J_MERRY_ANDY);
}

void unlocks_run_continued(const struct GameState *state)
{
    if (recording(state)) unlock(s_profile, BC_J_THROWBACK);
}

int unlocks_deck_hint(const struct Profile *profile, int deck, char lines[3][40])
{
    int value = DECKS[deck].value;
    switch (DECKS[deck].rule)
    {
        case DECK_DISCOVER:
            snprintf(lines[0], 40, "Discover at least");
            snprintf(lines[1], 40, "#5%d#- items from", value);
            snprintf(lines[2], 40, "your collection");
            return 3;
        case DECK_WIN_DECK:
            snprintf(lines[0], 40, "Win a run with");
            snprintf(lines[1], 40, "#5%s#-", profile_is_unlocked(profile, seedrun_deck_center(value)) ? g_deck_defs[value].name : "?????");
            snprintf(lines[2], 40, "on any difficulty");
            return 3;
        case DECK_WIN_STAKE:
            snprintf(lines[0], 40, "Win a run with any");
            snprintf(lines[1], 40, "deck on at least");
            snprintf(lines[2], 40, "#5%s#- difficulty", stake_get_def(value)->name);
            return 3;
    }
    return 0;
}

bool unlocks_tutorial_pending(const struct Profile *profile)
{
    return !(profile->tutorial & (PROFILE_TUTORIAL_DONE | PROFILE_TUTORIAL_BIG_BLIND));
}

bool unlocks_tutorial_run(const struct GameState *state, const char *seed)
{
    return recording(state) && !(s_profile->tutorial & PROFILE_TUTORIAL_DONE) && strcmp(seed, "TUTORIAL") == 0;
}

bool unlocks_tutorial_shop_seen(void) { return s_profile != NULL && (s_profile->tutorial & PROFILE_TUTORIAL_SHOP) != 0; }

int unlocks_tutorial_booster_fee(const struct GameState *state, const char *seed)
{
    return unlocks_tutorial_run(state, seed) && state->round == 1 && !(s_profile->tutorial & PROFILE_TUTORIAL_BIG_BLIND) ? 3 : 0;
}

void unlocks_tutorial_update(const struct GameState *state)
{
    if (!recording(state) || (s_profile->tutorial & PROFILE_TUTORIAL_DONE)) return;
    uint8_t *done = &s_profile->tutorial;
    if (state->stage == GAME_STAGE_SHOP) *done |= PROFILE_TUTORIAL_SHOP;
    if (state->stage == GAME_STAGE_BLINDS && state->round > 0) *done |= PROFILE_TUTORIAL_BIG_BLIND;
    if (state->stage == GAME_STAGE_INGAME && (*done & PROFILE_TUTORIAL_BIG_BLIND)) *done |= PROFILE_TUTORIAL_DONE;
}
