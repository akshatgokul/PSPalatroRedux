#include "jokers.h"
#include "ljrng.h"
#include "seedrun.h"
#include "tags.h"
#include "stakes.h"
#include "vouchers.h"
#include "challenges.h"
#include "decks.h"
#include <math.h>

// core/jokers.c

// ---------- Blueprint / Brainstorm ----------

bool joker_is_blueprint_compatible(int joker_type)
{
    if (joker_type < 0 || joker_type >= JOKER_TYPE_COUNT) return false;

    // Exact 29 jokers with blueprint_compat = false in vanilla game.lua P_CENTERS
    switch (joker_type)
    {
        case JOKER_TYPE_FOUR_FINGERS:
        case JOKER_TYPE_CREDIT_CARD:
        case JOKER_TYPE_CHAOS_THE_CLOWN:
        case JOKER_TYPE_DELAYED_GRAT:
        case JOKER_TYPE_PAREIDOLIA:
        case JOKER_TYPE_EGG:
        case JOKER_TYPE_SPLASH:
        case JOKER_TYPE_SIXTH_SENSE:
        case JOKER_TYPE_SHORTCUT:
        case JOKER_TYPE_CLOUD_9:
        case JOKER_TYPE_ROCKET:
        case JOKER_TYPE_MIDAS_MASK:
        case JOKER_TYPE_GIFT_CARD:
        case JOKER_TYPE_TURTLE_BEAN:
        case JOKER_TYPE_TO_THE_MOON:
        case JOKER_TYPE_JUGGLER:
        case JOKER_TYPE_DRUNKARD:
        case JOKER_TYPE_GOLDEN_JOKER:
        case JOKER_TYPE_TRADING_CARD:
        case JOKER_TYPE_MR_BONES:
        case JOKER_TYPE_TROUBADOUR:
        case JOKER_TYPE_SMEARED_JOKER:
        case JOKER_TYPE_SHOWMAN:
        case JOKER_TYPE_MERRY_ANDY:
        case JOKER_TYPE_OOPS_ALL_6S:
        case JOKER_TYPE_INVISIBLE_JOKER:
        case JOKER_TYPE_SATELLITE:
        case JOKER_TYPE_ASTRONOMER:
        case JOKER_TYPE_CHICOT:
            return false;
        default:
            return true;
    }
}

int joker_resolve_copy_index(const struct Joker jokers[], int count, int index)
{
    if (jokers == NULL || count <= 0 || index < 0 || index >= count) return -1;
    if (jokers[index].debuffed) return -1;

    int cur = index;
    bool copied = false;
    int steps = 0;

    while (jokers[cur].type == JOKER_TYPE_BLUEPRINT || jokers[cur].type == JOKER_TYPE_BRAINSTORM)
    {
        if (jokers[cur].debuffed) return -1;

        int next = -1;
        if (jokers[cur].type == JOKER_TYPE_BLUEPRINT)
        {
            next = cur + 1;
            if (next >= count) return -1;
        }
        else // JOKER_TYPE_BRAINSTORM
        {
            if (cur == 0) return -1;
            next = 0;
        }

        copied = true;
        steps++;
        // Cycle guard: a valid acyclic chain over `count` jokers has at most
        // `count - 1` hops (vanilla caps at #G.jokers.cards + 1).
        if (steps >= count) return -1;

        cur = next;
        if (cur == index) return -1;
    }

    if (jokers[cur].debuffed) return -1;
    if (copied && !joker_is_blueprint_compatible(jokers[cur].type)) return -1;

    return cur;
}

bool joker_is_copy_compatible(const struct Joker jokers[], int count, int index)
{
    if (jokers == NULL || count <= 0 || index < 0 || index >= count) return false;
    if (jokers[index].type != JOKER_TYPE_BLUEPRINT && jokers[index].type != JOKER_TYPE_BRAINSTORM) return false;

    return joker_resolve_copy_index(jokers, count, index) >= 0;
}

// ---------- Shop pool gates ----------

int joker_count_enhanced(const struct CardReferences *deck, int enhancement)
{
    int n = 0;
    for (int i = 0; i < deck->card_count; i++)
    {
        if (deck->cards[i]->enhancement == enhancement) n++;
    }
    return n;
}

bool joker_in_shop_pool(const struct GameState *state, int joker_type, bool gros_michel_extinct)
{
    int gate;
    switch (joker_type)
    {
        case JOKER_TYPE_GROS_MICHEL: return !gros_michel_extinct;
        case JOKER_TYPE_CAVENDISH:   return gros_michel_extinct;
        case JOKER_TYPE_STEEL_JOKER:   gate = CARD_ENHANCEMENT_STEEL; break;
        case JOKER_TYPE_STONE_JOKER:   gate = CARD_ENHANCEMENT_STONE; break;
        case JOKER_TYPE_GLASS_JOKER:   gate = CARD_ENHANCEMENT_GLASS; break;
        case JOKER_TYPE_GOLDEN_TICKET: gate = CARD_ENHANCEMENT_GOLD; break;
        case JOKER_TYPE_LUCKY_CAT:     gate = CARD_ENHANCEMENT_LUCKY; break;
        default: return true;
    }

    return joker_count_enhanced(&state->full_deck, gate) > 0;
}

// ---------- Seeded draws ----------

#define DRAW_KEY_LEN        64
#define DRAW_MAX_RESAMPLES  1000

bool joker_chance(const char *key, int oops_count, double odds)
{
    return pseudorandom(key) < ldexp(1.0, oops_count) / odds;
}

// pseudorandom_element: position of the pick in `ids`, which the game sorts first
static int pick_by_sort_id(const char *key, const int ids[], int count)
{
    int rank = pseudorandom_index(key, count);
    for (int i = 0; i < count; i++)
    {
        int before = 0;
        for (int j = 0; j < count; j++) before += ids[j] < ids[i] || (ids[j] == ids[i] && j < i);
        if (before == rank) return i;
    }
    return 0;
}

int joker_pick_slot(const char *key, const struct Jokers *jokers, const int slots[], int count)
{
    int ids[MAX_JOKERS];
    for (int i = 0; i < count; i++) ids[i] = jokers->jokers[slots[i]].sort_id;
    return slots[pick_by_sort_id(key, ids, count)];
}

int joker_sorted_cards(const struct GameState *state, const struct CardReferences *refs, struct Card *out[MAX_CARDS])
{
    const int32_t *ids = g_seedrun.card_sort_id;
    const struct Card *all = state->all_cards.cards;
    seedrun_number_cards(state);
    for (int i = 0; i < refs->card_count; i++)
    {
        struct Card *card = refs->cards[i];
        int j = i;
        for (; j > 0 && ids[out[j - 1] - all] > ids[card - all]; j--) out[j] = out[j - 1];
        out[j] = card;
    }
    return refs->card_count;
}

void joker_draw_front(const char *key, struct Card *card)
{
    // P_CARDS keys sorted as strings: C_2..C_9, C_A, C_J, C_K, C_Q, C_T, D_2, ...
    static const uint8_t suits[4] = { CARD_SUIT_CLUBS, CARD_SUIT_DIAMONDS, CARD_SUIT_HEARTS, CARD_SUIT_SPADES };
    static const uint8_t ranks[CARD_RANK_COUNT] = {
        CARD_RANK_2, CARD_RANK_3, CARD_RANK_4, CARD_RANK_5, CARD_RANK_6, CARD_RANK_7, CARD_RANK_8, CARD_RANK_9,
        CARD_RANK_ACE, CARD_RANK_JACK, CARD_RANK_KING, CARD_RANK_QUEEN, CARD_RANK_10
    };
    int front = pseudorandom_index(key, 4 * CARD_RANK_COUNT);
    card->suit = suits[front / CARD_RANK_COUNT];
    card->rank = ranks[front % CARD_RANK_COUNT];
}

int joker_run_ante(const struct GameState *state)
{
    return state->ante + g_seedrun.ante_offset;
}

// G.GAME.used_jokers: every joker / consumable that exists, also on offer in the shop or an open pack
static bool is_type_in_use(const struct GameState *state, enum ItemType set, int type)
{
    if (set == ITEM_TYPE_JOKER)
    {
        for (int i = 0; i < state->jokers.joker_count; i++)
        {
            if (state->jokers.jokers[i].type == type) return true;
        }
    }
    for (int i = 0; i < state->consumables.item_count; i++)
    {
        const struct ConsumableItem *item = &state->consumables.items[i];
        if (item->type != set) continue;
        if ((set == ITEM_TYPE_TAROT && item->tarot.type == type) ||
            (set == ITEM_TYPE_PLANET && item->planet.type == type) ||
            (set == ITEM_TYPE_SPECTRAL && item->spectral.type == type)) return true;
    }
    if (state->stage != GAME_STAGE_SHOP) return false;

    bool pack_open = state->sub_stage == GAME_SUBSTAGE_SHOP_BOOSTER_HAND || state->sub_stage == GAME_SUBSTAGE_SHOP_BOOSTER_NO_HAND;
    for (int pass = 0; pass < 2; pass++)
    {
        if (pass == 0 ? state->in_tag_pack : !pack_open) continue;
        const struct Item *items = pass == 0 ? state->shop.items : state->shop.booster_items;
        int count = pass == 0 ? state->shop.total_items : state->shop.booster_total_items;
        for (int i = 0; i < count && i < MAX_ITEM_TYPES; i++)
        {
            if (!items[i].available || items[i].type != set) continue;
            if ((set == ITEM_TYPE_JOKER && items[i].info.joker.type == type) ||
                (set == ITEM_TYPE_TAROT && items[i].info.tarot.type == type) ||
                (set == ITEM_TYPE_PLANET && items[i].info.planet.type == type) ||
                (set == ITEM_TYPE_SPECTRAL && items[i].info.spectral.type == type)) return true;
        }
    }
    return false;
}

// create_card's draw: an UNAVAILABLE entry is drawn again with "_resample2", "_resample3", ...
// With nothing available the game draws from a one-entry pool: returns -1.
static int draw_from_pool(const bool available[], int count, const char *pool_key)
{
    int first = 0;
    while (first < count && !available[first]) first++;
    if (first == count)
    {
        pseudoseed(pool_key);
        return -1;
    }

    char key[DRAW_KEY_LEN + 24];
    int pick = pseudorandom_index(pool_key, count);
    for (int it = 2; !available[pick]; it++)
    {
        if (it > DRAW_MAX_RESAMPLES) return first;  // only with a full key table (pr_overflowed)
        snprintf(key, sizeof(key), "%s_resample%d", pool_key, it);
        pick = pseudorandom_index(key, count);
    }
    return pick;
}

int joker_draw_consumable(const struct GameState *state, enum ItemType set, const char *append, int in_use)
{
    // P_CENTER_POOLS order. Tarots and Spectrals are already in it; the two hidden Spectrals sit at the end, never available.
    static const uint8_t planets[PLANET_TYPE_COUNT] = {
        PLANET_TYPE_MERCURY, PLANET_TYPE_VENUS, PLANET_TYPE_EARTH, PLANET_TYPE_MARS, PLANET_TYPE_JUPITER, PLANET_TYPE_SATURN,
        PLANET_TYPE_URANUS, PLANET_TYPE_NEPTUNE, PLANET_TYPE_PLUTO, PLANET_TYPE_PLANET_X, PLANET_TYPE_CERES, PLANET_TYPE_ERIS
    };
    int count = set == ITEM_TYPE_TAROT ? TAROT_TYPE_COUNT : set == ITEM_TYPE_PLANET ? PLANET_TYPE_COUNT : SPECTRAL_TYPE_COUNT;
    const char *name = set == ITEM_TYPE_TAROT ? "Tarot" : set == ITEM_TYPE_PLANET ? "Planet" : "Spectral";
    bool showman = joker_showman_allows_duplicates(state->jokers.jokers, state->jokers.joker_count);
    const struct ChallengeDef *challenge = challenge_active();

    bool available[TAROT_TYPE_COUNT];
    for (int i = 0; i < count; i++)
    {
        int type = set == ITEM_TYPE_PLANET ? planets[i] : i;
        available[i] = showman || !(type == in_use || is_type_in_use(state, set, type));
        if (set == ITEM_TYPE_TAROT && challenge_is_banned(challenge, CH_BAN_TAROT, type)) available[i] = false;
        if (set == ITEM_TYPE_SPECTRAL &&
            (type >= SPECTRAL_TYPE_POOL_COUNT || challenge_is_banned(challenge, CH_BAN_SPECTRAL, type))) available[i] = false;
        // secret-hand planets need the hand to have been played
        if (set == ITEM_TYPE_PLANET &&
            ((type == PLANET_TYPE_PLANET_X && state->stats.poker_hands_played[GAME_POKER_HAND_FIVE_OF_A_KIND] == 0) ||
             (type == PLANET_TYPE_CERES && state->stats.poker_hands_played[GAME_POKER_HAND_FLUSH_HOUSE] == 0) ||
             (type == PLANET_TYPE_ERIS && state->stats.poker_hands_played[GAME_POKER_HAND_FLUSH_FIVE] == 0))) available[i] = false;
    }

    char key[DRAW_KEY_LEN];
    snprintf(key, sizeof(key), "%s%s%d", name, append, joker_run_ante(state));
    int pick = draw_from_pool(available, count, key);
    if (pick < 0) return set == ITEM_TYPE_TAROT ? TAROT_TYPE_STRENGTH : set == ITEM_TYPE_PLANET ? PLANET_TYPE_PLUTO : SPECTRAL_TYPE_INCANTATION;
    return set == ITEM_TYPE_PLANET ? planets[pick] : pick;
}

struct Joker joker_draw_new(const struct GameState *state, int rarity, const char *append)
{
    char key[DRAW_KEY_LEN];
    int ante = joker_run_ante(state);

    if (rarity < 0 || rarity == JOKER_RARITY_LEGENDARY)     // rolled even when The Soul overrides it
    {
        snprintf(key, sizeof(key), "rarity%d%s", ante, append);
        double roll = pseudorandom(key);
        if (rarity < 0) rarity = roll > 0.95 ? JOKER_RARITY_RARE : roll > 0.7 ? JOKER_RARITY_UNCOMMON : JOKER_RARITY_COMMON;
    }

    bool showman = joker_showman_allows_duplicates(state->jokers.jokers, state->jokers.joker_count);
    bool extinct = g_joker_types[JOKER_TYPE_CAVENDISH].enabled;
    int types[JOKER_TYPE_COUNT];
    bool available[JOKER_TYPE_COUNT];
    int count = 0;
    for (int type = 0; type < JOKER_TYPE_COUNT; type++)
    {
        if (g_joker_types[type].rarity != rarity) continue;
        types[count] = type;
        available[count++] = (showman || !is_type_in_use(state, ITEM_TYPE_JOKER, type)) &&
            joker_in_shop_pool(state, type, extinct) && !challenge_is_banned(challenge_active(), CH_BAN_JOKER, type);
    }
    if (rarity == JOKER_RARITY_LEGENDARY) snprintf(key, sizeof(key), "Joker4");     // 1.0.1o common_events.lua:1971,2052: no append, no ante
    else snprintf(key, sizeof(key), "Joker%d%s%d", rarity + 1, append, ante);
    int pick = draw_from_pool(available, count, key);

    struct Joker joker;
    memset(&joker, 0, sizeof(joker));
    joker.type = (uint8_t)(pick < 0 ? JOKER_TYPE_JOKER : types[pick]);
    if (joker.type == JOKER_TYPE_TO_DO_LIST) joker.param1 = joker_draw_to_do(state, GAME_POKER_HAND_NONE);

    // poll_edition('edi'..append..ante)
    snprintf(key, sizeof(key), "edi%s%d", append, ante);
    double poll = pseudorandom(key);
    double rate = voucher_edition_rate(state);
    if (poll > 1 - 0.003) joker.edition = CARD_EDITION_NEGATIVE;
    else if (poll > 1 - 0.006 * rate) joker.edition = CARD_EDITION_POLYCHROME;
    else if (poll > 1 - 0.02 * rate) joker.edition = CARD_EDITION_HOLOGRAPHIC;
    else if (poll > 1 - 0.04 * rate) joker.edition = CARD_EDITION_FOIL;
    return joker;
}

int joker_draw_to_do(const struct GameState *state, int exclude)
{
    // pairs(G.GAME.hands) order of the game's LuaJIT (pool_data.c bala_hand_pairs)
    static const uint8_t order[GAME_POKER_HAND_COUNT - 1] = {
        GAME_POKER_HAND_FLUSH_HOUSE, GAME_POKER_HAND_FULL_HOUSE, GAME_POKER_HAND_FLUSH, GAME_POKER_HAND_PAIR,
        GAME_POKER_HAND_HIGH_CARD, GAME_POKER_HAND_STRAIGHT_FLUSH, GAME_POKER_HAND_STRAIGHT, GAME_POKER_HAND_TWO_PAIR,
        GAME_POKER_HAND_FLUSH_FIVE, GAME_POKER_HAND_FIVE_OF_A_KIND, GAME_POKER_HAND_THREE_OF_A_KIND, GAME_POKER_HAND_FOUR_OF_A_KIND
    };
    int hands[GAME_POKER_HAND_COUNT];
    int count = 0;
    for (int i = 0; i < GAME_POKER_HAND_COUNT - 1; i++)
    {
        int hand = order[i];
        bool visible = hand == GAME_POKER_HAND_FLUSH_HOUSE ? state->flush_house_enabled :
                       hand == GAME_POKER_HAND_FLUSH_FIVE ? state->flush_five_enabled :
                       hand == GAME_POKER_HAND_FIVE_OF_A_KIND ? state->five_of_a_kind_enabled : true;
        if (hand != exclude && visible) hands[count++] = hand;
    }
    return hands[pseudorandom_index("to_do", count)];
}

int joker_hand_size_bonus(const struct Joker *joker)
{
    if (joker->debuffed) return 0;
    switch (joker->type)
    {
        case JOKER_TYPE_JUGGLER:     return 1;
        case JOKER_TYPE_TROUBADOUR:  return 2;
        case JOKER_TYPE_MERRY_ANDY:  return -1;
        case JOKER_TYPE_STUNTMAN:    return -2;
        case JOKER_TYPE_TURTLE_BEAN: return joker->param1;
        default:                     return 0;
    }
}

void joker_on_deck_change(struct GameState *state, const struct Joker *joker, int sign)
{
    if (joker->debuffed) return;
    int discards = joker->type == JOKER_TYPE_DRUNKARD ? 1 : joker->type == JOKER_TYPE_MERRY_ANDY ? 3 : 0;
    state->current_discards = MAX(0, state->current_discards + sign * discards);
}

void joker_set_debuffed(struct GameState *state, struct Joker *joker, bool debuffed)
{
    if (joker->debuffed == debuffed) return;
    joker->debuffed = false;
    joker_on_deck_change(state, joker, debuffed ? -1 : 1);
    joker->debuffed = debuffed;
}

int joker_madness_pick(const struct Jokers *jokers, int self, const bool sliced[])
{
    int slots[MAX_JOKERS];
    int count = 0;
    for (int i = 0; i < jokers->joker_count; i++)
    {
        if (i != self && stake_joker_can_destroy(&jokers->jokers[i]) && !(sliced != NULL && sliced[i])) slots[count++] = i;
    }
    return count > 0 ? joker_pick_slot("madness", jokers, slots, count) : -1;
}

// ---------- Suit / face / scoring predicates ----------

bool joker_card_is_suit(const struct Card *card, int suit, bool smeared)
{
    if (card->enhancement == CARD_ENHANCEMENT_STONE) return false;
    if (card->enhancement == CARD_ENHANCEMENT_WILD) return true;
    // suit ids alternate red/black: Hearts 0, Clubs 1, Diamonds 2, Spades 3
    if (smeared) return (card->suit & 1) == (suit & 1);
    return card->suit == suit;
}

bool joker_card_is_face(const struct Card *card, bool pareidolia)
{
    if (pareidolia) return true;
    if (card->enhancement == CARD_ENHANCEMENT_STONE) return false;
    return card->rank == CARD_RANK_JACK || card->rank == CARD_RANK_QUEEN || card->rank == CARD_RANK_KING;
}

bool joker_blackboard_active(struct Card *const held[], int held_count, bool smeared)
{
    for (int i = 0; i < held_count; i++)
    {
        if (!hands_card_is_suit(held[i], CARD_SUIT_CLUBS, smeared) &&
            !hands_card_is_suit(held[i], CARD_SUIT_SPADES, smeared)) return false;
    }
    return true;
}

// Vanilla fills each suit at most once: non-Wild cards first (first matching
// suit in `order` that is still empty), then Wild cards the same way.
static void fill_suits_once(struct Card *const cards[], int count, bool smeared, const int order[4], bool wild_pass, bool debuffed_too, int suits[4])
{
    for (int i = 0; i < count; i++)
    {
        if (cards[i]->debuffed && !debuffed_too) continue;
        if ((cards[i]->enhancement == CARD_ENHANCEMENT_WILD) != wild_pass) continue;
        for (int k = 0; k < 4; k++)
        {
            if (joker_card_is_suit(cards[i], order[k], smeared) && suits[order[k]] == 0)
            {
                suits[order[k]]++;
                break;
            }
        }
    }
}

bool joker_flower_pot_active(struct Card *const scoring[], int scoring_count, bool smeared)
{
    static const int order[4] = { CARD_SUIT_HEARTS, CARD_SUIT_DIAMONDS, CARD_SUIT_SPADES, CARD_SUIT_CLUBS };
    int suits[4] = { 0, 0, 0, 0 };
    fill_suits_once(scoring, scoring_count, smeared, order, false, true, suits);      // 1.0.1o card.lua:3814: is_suit(suit, true) ignores the debuff
    fill_suits_once(scoring, scoring_count, smeared, order, true, false, suits);
    return suits[0] > 0 && suits[1] > 0 && suits[2] > 0 && suits[3] > 0;
}

bool joker_seeing_double_active(struct Card *const scoring[], int scoring_count, bool smeared)
{
    static const int wild_order[4] = { CARD_SUIT_CLUBS, CARD_SUIT_DIAMONDS, CARD_SUIT_SPADES, CARD_SUIT_HEARTS };
    int suits[4] = { 0, 0, 0, 0 };

    // non-Wild cards count every suit they match
    for (int i = 0; i < scoring_count; i++)
    {
        if (scoring[i]->debuffed) continue;
        if (scoring[i]->enhancement == CARD_ENHANCEMENT_WILD) continue;
        for (int s = 0; s < 4; s++)
        {
            if (joker_card_is_suit(scoring[i], s, smeared)) suits[s]++;
        }
    }
    // Wild cards fill Clubs first, then any other still-empty suit
    fill_suits_once(scoring, scoring_count, smeared, wild_order, true, false, suits);

    return suits[CARD_SUIT_CLUBS] > 0 &&
           (suits[CARD_SUIT_HEARTS] > 0 || suits[CARD_SUIT_DIAMONDS] > 0 || suits[CARD_SUIT_SPADES] > 0);
}

void card_set_enhancement(struct Card *card, int enhancement)
{
    card->enhancement = (uint8_t)enhancement;
    card->played_this_ante = false;
    if (card->perma_debuff) card->perma_debuff = card->debuffed = false;
}

int joker_stencil_mult(const struct GameState *state)
{
    int mult = state->joker_slots + state->jokers.negative_count - state->jokers.joker_count;
    for (int i = 0; i < state->jokers.joker_count; i++) mult += state->jokers.jokers[i].type == JOKER_TYPE_JOKER_STENCIL;
    return mult;
}

int joker_bootstraps_mult(int dollars)
{
    // math.floor(dollars / 5) >= 1; nothing at or below $4 (including debt)
    return dollars >= 5 ? 2 * (dollars / 5) : 0;
}

// ---------- Remaining 22 enabled jokers ----------

int joker_astronomer_planet_price(int base_price, bool has_astronomer)
{
    return has_astronomer ? 0 : base_price;
}

int joker_astronomer_booster_price(int booster_type, int base_price, bool has_astronomer)
{
    if (has_astronomer && booster_type == BOOSTER_PACK_TYPE_CELESTIAL) return 0;
    return base_price;
}

int joker_baseball_card_triggers(const struct Joker jokers[], int count, int target_index, int target_rarity)
{
    if (target_rarity != JOKER_RARITY_UNCOMMON) return 0;

    int triggers = 0;
    for (int i = 0; i < count; i++)
    {
        if (i == target_index) continue;
        int resolved = joker_resolve_copy_index(jokers, count, i);
        if (resolved >= 0 && jokers[resolved].type == JOKER_TYPE_BASEBALL_CARD && resolved != target_index)
        {
            triggers++;
        }
    }
    return triggers;
}

bool joker_burnt_joker_triggers(int discards_used_before, bool is_hook_discard)
{
    return !is_hook_discard && discards_used_before <= 0;
}

bool joker_card_sharp_active(int played_this_round)
{
    // Vanilla: G.GAME.hands[scoring_name].played_this_round > 1
    return played_this_round > 1;
}

int joker_consumable_occupied_slots(const struct Consumables *consumables)
{
    int occupied = 0;
    for (int i = 0; i < consumables->item_count; i++)
    {
        int edition = CARD_EDITION_BASE;
        switch (consumables->items[i].type)
        {
            case ITEM_TYPE_PLANET:   edition = consumables->items[i].planet.edition;   break;
            case ITEM_TYPE_TAROT:    edition = consumables->items[i].tarot.edition;    break;
            case ITEM_TYPE_SPECTRAL: edition = consumables->items[i].spectral.edition; break;
            default: break;
        }
        if (edition != CARD_EDITION_NEGATIVE) occupied++;
    }
    return occupied;
}

bool joker_cartomancer_can_create(const struct Consumables *consumables, int consumable_slots)
{
    return consumables->item_count < MAX_CONSUMABLES &&
           joker_consumable_occupied_slots(consumables) < consumable_slots;
}

int joker_certificate_pick_seal(void)
{
    // card.lua:2397
    double roll = pseudorandom("certsl");
    return roll > 0.75 ? CARD_SEAL_RED : roll > 0.5 ? CARD_SEAL_BLUE : roll > 0.25 ? CARD_SEAL_GOLD : CARD_SEAL_PURPLE;
}

bool joker_certificate_create_card(struct GameState *state)
{
    struct Card *card = seedrun_new_card(state, NULL);
    if (card == NULL) return false;
    joker_draw_front("cert_fr", card);
    card->enhancement = CARD_ENHANCEMENT_NONE;
    card->edition = CARD_EDITION_BASE;
    card->seal = (uint8_t)joker_certificate_pick_seal();
    card->draw.alpha = 1.0f;
    card->draw.scale = 1.0f;

    state->full_deck.cards[state->full_deck.card_count++] = card;
    state->hand.cards[state->hand.card_count++] = card;
    return true;
}

bool joker_chicot_should_disable_boss(bool is_boss, bool already_disabled)
{
    return is_boss && !already_disabled;
}

void joker_diet_cola_on_sell(struct GameState *state)
{
    tag_add(state, TAG_DOUBLE, GAME_POKER_HAND_NONE);
}

void joker_egg_end_of_round(struct Joker *egg)
{
    egg->sell_bonus += 3;
}

void joker_flash_card_on_reroll(struct Joker *joker)
{
    joker->param1 += 2;
}

void joker_gift_card_end_of_round(struct Jokers *jokers, struct Consumables *consumables)
{
    for (int i = 0; i < jokers->joker_count; i++)
    {
        jokers->jokers[i].sell_bonus += 1;
    }
    for (int i = 0; i < consumables->item_count; i++)
    {
        switch (consumables->items[i].type)
        {
            case ITEM_TYPE_PLANET:   consumables->items[i].planet.sell_bonus += 1;   break;
            case ITEM_TYPE_TAROT:    consumables->items[i].tarot.sell_bonus += 1;    break;
            case ITEM_TYPE_SPECTRAL: consumables->items[i].spectral.sell_bonus += 1; break;
            default: break;
        }
    }
}

bool joker_hallucination_can_create(const struct Consumables *consumables, int consumable_slots)
{
    return consumables->item_count < MAX_CONSUMABLES &&
           joker_consumable_occupied_slots(consumables) < consumable_slots;
}

bool joker_luchador_should_disable_boss(int stage, bool is_boss, bool already_disabled)
{
    return stage == GAME_STAGE_INGAME && is_boss && !already_disabled;
}

int joker_matador_dollars(bool blind_triggered)
{
    return blind_triggered ? 8 : 0;
}

bool joker_mr_bones_saves(double score, double blind_score)
{
    if (blind_score <= 0.0) return false;
    // Vanilla: G.GAME.chips / G.GAME.blind.chips >= 0.25
    return (score / blind_score) >= 0.25;
}

bool joker_perkeo_duplicate_consumable(struct Consumables *consumables)
{
    if (consumables->item_count <= 0 || consumables->item_count >= MAX_CONSUMABLES) return false;

    int ids[MAX_CONSUMABLES];
    for (int i = 0; i < consumables->item_count; i++) ids[i] = consumables->items[i].sort_id;
    struct ConsumableItem copy = consumables->items[pick_by_sort_id("perkeo", ids, consumables->item_count)];
    copy.sort_id = seedrun_new_sort_id();
    switch (copy.type)
    {
        case ITEM_TYPE_PLANET:
            copy.planet.edition = CARD_EDITION_NEGATIVE;
            break;
        case ITEM_TYPE_TAROT:
            copy.tarot.edition = CARD_EDITION_NEGATIVE;
            break;
        case ITEM_TYPE_SPECTRAL:
            copy.spectral.edition = CARD_EDITION_NEGATIVE;
            break;
        default:
            return false;
    }

    consumables->items[consumables->item_count++] = copy;
    return true;
}

double joker_x_mult(const struct Joker *joker)
{
    // a Joker that never grew has no x_mult
    return fabs(joker->x_mult * 100.0 - joker->param1) < 0.5 ? joker->x_mult : joker->param1 / 100.0;
}

static void grow_x_mult(struct Joker *joker, double by)
{
    joker->x_mult = joker_x_mult(joker) + by;
    joker->param1 = (int)floor(joker->x_mult * 100.0 + 0.5);
}

bool joker_ramen_on_discard(struct Joker *joker, int cards_discarded)
{
    // param1 stores X-mult x100 (starts at 200 = X2.00; -1 per discarded card). card.lua:2758
    while (cards_discarded-- > 0)
    {
        if (joker_x_mult(joker) - 0.01 <= 1.0) return true;     // eaten
        grow_x_mult(joker, -0.01);
    }
    return false;
}

bool joker_reserved_parking_eligible(const struct Card *card, bool pareidolia)
{
    if (card->debuffed) return false;
    return joker_card_is_face(card, pareidolia);
}

bool joker_showman_allows_duplicates(const struct Joker jokers[], int count)
{
    for (int i = 0; i < count; i++)
    {
        if (!jokers[i].debuffed && jokers[i].type == JOKER_TYPE_SHOWMAN) return true;
    }
    return false;
}

bool joker_sixth_sense_triggers(int hands_played_in_round, struct Card *const played[], int played_count)
{
    if (hands_played_in_round != 0 || played_count != 1) return false;
    const struct Card *card = played[0];
    return card->enhancement != CARD_ENHANCEMENT_STONE && card->rank == CARD_RANK_6;   // a debuffed 6 counts (card.lua:2604 get_id)
}

bool joker_trading_card_triggers(int discards_used_before, int discarded_count)
{
    return discards_used_before <= 0 && discarded_count == 1;
}

bool joker_turtle_bean_end_of_round(struct Joker *joker)
{
    joker->param1 -= 1;
    if (joker->param1 <= 0)
    {
        joker->param1 = 0;
        return true; // eaten
    }
    return false;
}

// ---------- Scaling jokers (vanilla card.lua calculate_joker, 1.0.1o values) ----------

#define LOYALTY_EVERY       5
#define YORICK_DISCARDS     23

bool joker_on_hand_before(struct Joker *joker, struct Card *const played[], int played_count,
                          bool has_straight, const int hands_played[], int hand)
{
    if (joker->debuffed) return false;
    switch (joker->type)
    {
        case JOKER_TYPE_VAMPIRE:
        {
            int stripped = 0;
            for (int i = 0; i < played_count; i++)
            {
                if (played[i]->enhancement != CARD_ENHANCEMENT_NONE && !played[i]->debuffed && !played[i]->vampired)
                {
                    card_set_enhancement(played[i], CARD_ENHANCEMENT_NONE);
                    played[i]->vampired = true;
                    stripped++;
                }
            }
            grow_x_mult(joker, 0.1 * stripped);
            return stripped > 0;
        }
        case JOKER_TYPE_OBELISK:
        {
            for (int h = GAME_POKER_HAND_NONE + 1; h < GAME_POKER_HAND_COUNT; h++)
            {
                if (h != hand && hands_played[h] >= hands_played[hand])
                {
                    grow_x_mult(joker, 0.2);
                    return true;
                }
            }
            // this hand is the strictly most played one
            bool was_charged = joker_x_mult(joker) > 1.0;
            joker->param1 = 100;
            joker->x_mult = 1.0;
            return was_charged;
        }
        case JOKER_TYPE_RUNNER:
            if (!has_straight) return false;
            joker->param1 += 15;
            return true;
        case JOKER_TYPE_SQUARE_JOKER:
            if (played_count != 4) return false;
            joker->param1 += 4;
            return true;
        default:
            return false;
    }
}

void joker_loyalty_on_hand_played(struct Joker *joker)
{
    // counts absolute hands, so it keeps ticking while debuffed
    if (joker->type != JOKER_TYPE_LOYALTY_CARD) return;
    joker->param1 = joker->param1 > 0 ? joker->param1 - 1 : LOYALTY_EVERY;
}

bool joker_loyalty_active(int remaining)
{
    return remaining == LOYALTY_EVERY;
}

bool joker_on_card_scored(struct Joker *joker, const struct Card *card)
{
    if (joker->debuffed || joker->type != JOKER_TYPE_WEE_JOKER) return false;
    if (card->enhancement == CARD_ENHANCEMENT_STONE || card->rank != CARD_RANK_2) return false;
    joker->param1 += 8;
    return true;
}

bool joker_on_card_discarded(struct Joker *joker, const struct Card *card, bool smeared)
{
    if (joker->debuffed) return false;
    switch (joker->type)
    {
        case JOKER_TYPE_CASTLE:
            if (card->debuffed || !joker_card_is_suit(card, joker->param2, smeared)) return false;
            joker->param1 += 3;
            return true;
        case JOKER_TYPE_HIT_THE_ROAD:
            if (card->debuffed || card->enhancement == CARD_ENHANCEMENT_STONE || card->rank != CARD_RANK_JACK) return false;
            joker->param1 += 50;
            return true;
        case JOKER_TYPE_YORICK:
            // starts at X1, gains X1 every 23 cards discarded
            if (--joker->param2 > 0) return false;
            joker->param2 = 23;
            joker->param1 += 100;
            return true;
        default:
            return false;
    }
}

bool joker_on_planet_used(struct Joker *joker)
{
    if (joker->debuffed || joker->type != JOKER_TYPE_CONSTELLATION) return false;
    grow_x_mult(joker, 0.1);
    return true;
}

bool joker_on_card_sold(struct Joker *joker)
{
    if (joker->debuffed || joker->type != JOKER_TYPE_CAMPFIRE) return false;
    joker->param1 += 25;
    return true;
}

bool joker_on_playing_cards_added(struct Joker *joker, int count)
{
    if (joker->debuffed || joker->type != JOKER_TYPE_HOLOGRAM || count <= 0) return false;
    joker->param1 += 25 * count;
    return true;
}

bool joker_on_cards_destroyed(struct Joker *joker, int faces, int glass)
{
    if (joker->debuffed) return false;
    if (joker->type == JOKER_TYPE_CANIO && faces > 0)
    {
        joker->param1 += 100 * faces;
        return true;
    }
    if (joker->type == JOKER_TYPE_GLASS_JOKER && glass > 0)
    {
        joker->param1 += 75 * glass;
        return true;
    }
    return false;
}

bool joker_on_round_won(struct Joker *joker, bool boss_defeated)
{
    if (joker->debuffed) return false;
    if ((joker->type == JOKER_TYPE_CAMPFIRE && boss_defeated) || joker->type == JOKER_TYPE_HIT_THE_ROAD)
    {
        bool was_charged = joker->param1 > 100;
        joker->param1 = 100;
        return was_charged;
    }
    return false;
}

int joker_erosion_mult(int starting_deck_size, int deck_count)
{
    return starting_deck_size > deck_count ? 4 * (starting_deck_size - deck_count) : 0;
}

// ---------- Invisible Joker, Fortune Teller, Mail-In Rebate (1.0.1o) ----------

bool joker_invisible_end_of_round(struct Joker *joker)
{
    // balatro_src/card.lua:2862-2872
    if (joker->debuffed || joker->type != JOKER_TYPE_INVISIBLE_JOKER) return false;
    joker->param1 += 1;
    return joker->param1 >= INVISIBLE_JOKER_ROUNDS;
}

bool joker_invisible_on_sell(struct Jokers *jokers, int self_index, int max_slots)
{
    // balatro_src/card.lua:2299-2322
    if (self_index < 0 || self_index >= jokers->joker_count) return false;
    const struct Joker *self = &jokers->jokers[self_index];
    if (self->debuffed || self->type != JOKER_TYPE_INVISIBLE_JOKER) return false;
    if (self->param1 < INVISIBLE_JOKER_ROUNDS) return false;
    if (jokers->joker_count <= 1) return false;
    // Lua checks `#G.jokers.cards <= G.jokers.config.card_limit` before self is removed
    if (jokers->joker_count > max_slots || jokers->joker_count >= MAX_JOKERS) return false;

    int slots[MAX_JOKERS];
    int count = 0;
    for (int i = 0; i < jokers->joker_count; i++)
    {
        if (i != self_index) slots[count++] = i;
    }
    int src_idx = joker_pick_slot("invisible", jokers, slots, count);

    struct Joker copy = jokers->jokers[src_idx];
    copy.sort_id = seedrun_new_sort_id();
    // card.lua:2312: strip Negative edition when copying
    if (copy.edition == CARD_EDITION_NEGATIVE) copy.edition = CARD_EDITION_BASE;
    // card.lua:2313: reset invis_rounds if copying another Invisible Joker
    if (copy.type == JOKER_TYPE_INVISIBLE_JOKER) copy.param1 = 0;
    // copy_card builds a new To Do List first, which draws a hand that the copy then overwrites
    if (copy.type == JOKER_TYPE_TO_DO_LIST) pseudoseed("to_do");

    jokers->jokers[jokers->joker_count++] = copy;
    return true;
}

int joker_cloud_9_dollars(const struct CardReferences *full_deck)
{
    int nines = 0;
    for (int i = 0; i < full_deck->card_count; i++)
        nines += full_deck->cards[i]->rank == CARD_RANK_9 && full_deck->cards[i]->enhancement != CARD_ENHANCEMENT_STONE;
    return nines;
}

bool joker_drivers_license_active(const struct CardReferences *full_deck)
{
    int enhanced = 0;
    for (int i = 0; i < full_deck->card_count; i++) enhanced += full_deck->cards[i]->enhancement != CARD_ENHANCEMENT_NONE;
    return enhanced >= 16;
}

int joker_satellite_dollars(uint16_t planets_used)
{
    int count = 0;
    for (; planets_used != 0; planets_used >>= 1) count += planets_used & 1;
    return count;
}

int joker_fortune_teller_mult(int tarots_used)
{
    // balatro_src/game.lua:457, card.lua:3947-3954
    return tarots_used > 0 ? tarots_used : 0;
}

int joker_mail_in_rebate_dollars(const struct Card *card, int target_rank)
{
    // balatro_src/game.lua:454 config = {extra = 3}, card.lua:2738-2747
    if (card == NULL || card->debuffed || card->enhancement == CARD_ENHANCEMENT_STONE) return 0;
    return card->rank == target_rank ? 5 : 0;
}
