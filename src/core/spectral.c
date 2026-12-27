#include "spectral.h"
#include "jokers.h"
#include "ljrng.h"
#include "seedrun.h"
#include "shop.h"
#include "rng.h"
#include "decks.h"

// core/spectral.c — vanilla Spectral effects (card.lua use_consumeable).

static const uint8_t g_spectral_card_enhancements[] = {
    // P_CENTER_POOLS.Enhanced minus m_stone
    CARD_ENHANCEMENT_BONUS, CARD_ENHANCEMENT_MULT, CARD_ENHANCEMENT_WILD, CARD_ENHANCEMENT_GLASS,
    CARD_ENHANCEMENT_STEEL, CARD_ENHANCEMENT_GOLD, CARD_ENHANCEMENT_LUCKY
};

static void refs_remove(struct CardReferences *refs, struct Card *card)
{
    for (int i = 0; i < refs->card_count; i++)
    {
        if (refs->cards[i] != card) continue;
        for (int j = i + 1; j < refs->card_count; j++) refs->cards[j - 1] = refs->cards[j];
        refs->card_count--;
        return;
    }
}

static void destroy_hand_card(struct GameState *gs, struct Card *card, struct SpectralResult *res)
{
    if (card->selected) gs->selected_cards_count--;
    refs_remove(&gs->hand, card);
    refs_remove(&gs->full_deck, card);
    res->destroyed[res->destroyed_count++] = card;
}

// New playing card in hand + full deck (vanilla create_playing_card / Cryptid copy)
static struct Card *add_hand_card(struct GameState *gs, const struct Card *proto, struct SpectralResult *res)
{
    if (res->created_count >= SPECTRAL_MAX_CREATED) return NULL;
    // the destroyed card is still shown to the Jokers afterwards
    struct Card *card = seedrun_new_card(gs, res->destroyed_count > 0 ? res->destroyed[0] : NULL);
    if (card == NULL) return NULL;
    *card = *proto;
    card->selected = false;
    card->face_down = false;    // Cryptid: copy_card makes a face-up card
    gs->full_deck.cards[gs->full_deck.card_count++] = card;
    gs->hand.cards[gs->hand.card_count++] = card;
    res->created[res->created_count++] = card;
    return card;
}

static struct Card *first_selected(const struct GameState *gs)
{
    for (int i = 0; i < gs->hand.card_count; i++)
    {
        if (gs->hand.cards[i]->selected) return gs->hand.cards[i];
    }
    return NULL;
}

void spectral_unselect_hand(struct GameState *gs)
{
    // cardarea.lua:201: the card The Cerulean Bell forces stays
    gs->selected_cards_count = 0;
    for (int i = 0; i < gs->hand.card_count; i++)
    {
        struct Card *card = gs->hand.cards[i];
        card->selected = card->selected && card->forced_selection;
        gs->selected_cards_count += card->selected;
    }
}

static bool has_joker_room(const struct GameState *gs)
{
    // Negative jokers do not occupy slots
    return (gs->jokers.joker_count - gs->jokers.negative_count) < gs->joker_slots;
}

static int random_editionless_joker(const struct GameState *gs, const char *key)
{
    int pool[MAX_JOKERS];
    int count = 0;
    for (int i = 0; i < gs->jokers.joker_count; i++)
    {
        if (gs->jokers.jokers[i].edition == CARD_EDITION_BASE) pool[count++] = i;
    }
    if (count == 0) return -1;
    return joker_pick_slot(key, &gs->jokers, pool, count);
}

// Destroy every non-Eternal joker except `keep` (Ankh/Hex).
static void keep_only_joker(struct GameState *gs, int keep)
{
    int dst = 0;
    int neg = 0;
    for (int i = 0; i < gs->jokers.joker_count; i++)
    {
        if (i == keep || gs->jokers.jokers[i].eternal)
        {
            if (dst != i) gs->jokers.jokers[dst] = gs->jokers.jokers[i];
            if (gs->jokers.jokers[dst].edition == CARD_EDITION_NEGATIVE) neg++;
            dst++;
        }
        else
        {
            if (gs->jokers.jokers[i].type == JOKER_TYPE_CHAOS_THE_CLOWN && !gs->jokers.jokers[i].debuffed) shop_add_free_rerolls(gs, -1);
            joker_on_deck_change(gs, &gs->jokers.jokers[i], -1);
        }
    }
    gs->jokers.joker_count = (uint16_t)dst;
    gs->jokers.negative_count = (uint16_t)neg;
}

bool spectral_can_use(const struct GameState *gs, int type, bool hand_active)
{
    switch (type)
    {
        case SPECTRAL_TYPE_BLACK_HOLE:
            return true;
        case SPECTRAL_TYPE_WRAITH:
        case SPECTRAL_TYPE_SOUL:
            return has_joker_room(gs);
        case SPECTRAL_TYPE_ANKH:
            // needs a joker, a limit > 1 and room for the copy (check_use)
            return gs->jokers.joker_count > 0 && gs->joker_slots + gs->jokers.negative_count > 1 && has_joker_room(gs);
        case SPECTRAL_TYPE_ECTOPLASM:
        case SPECTRAL_TYPE_HEX:
            for (int i = 0; i < gs->jokers.joker_count; i++)
            {
                if (gs->jokers.jokers[i].edition == CARD_EDITION_BASE) return true;
            }
            return false;
        case SPECTRAL_TYPE_FAMILIAR:
        case SPECTRAL_TYPE_GRIM:
        case SPECTRAL_TYPE_INCANTATION:
        case SPECTRAL_TYPE_IMMOLATE:
        case SPECTRAL_TYPE_SIGIL:
        case SPECTRAL_TYPE_OUIJA:
            return hand_active && gs->hand.card_count > 1;
        case SPECTRAL_TYPE_AURA:
        {
            if (!hand_active || gs->selected_cards_count != 1) return false;
            const struct Card *card = first_selected(gs);
            return card != NULL && card->edition == CARD_EDITION_BASE;
        }
        case SPECTRAL_TYPE_TALISMAN:
        case SPECTRAL_TYPE_DEJA_VU:
        case SPECTRAL_TYPE_TRANCE:
        case SPECTRAL_TYPE_MEDIUM:
        case SPECTRAL_TYPE_CRYPTID:
            return hand_active && gs->selected_cards_count == 1 && first_selected(gs) != NULL;
    }
    return false;
}

static void use_destroy_and_create(struct GameState *gs, int type, struct SpectralResult *res)
{
    // {'S','H','D','C'} in every create event (card.lua:1268)
    static const uint8_t suits[4] = { CARD_SUIT_SPADES, CARD_SUIT_HEARTS, CARD_SUIT_DIAMONDS, CARD_SUIT_CLUBS };
    struct Card *cards[MAX_CARDS];
    int hand_count = joker_sorted_cards(gs, &gs->hand, cards);
    destroy_hand_card(gs, cards[pseudorandom_index("random_destroy", hand_count)], res);

    const char *key = type == SPECTRAL_TYPE_FAMILIAR ? "familiar_create" : type == SPECTRAL_TYPE_GRIM ? "grim_create" : "incantation_create";
    int count = type == SPECTRAL_TYPE_FAMILIAR ? 3 : (type == SPECTRAL_TYPE_GRIM ? 2 : 4);
    for (int i = 0; i < count; i++)
    {
        struct Card proto;
        memset(&proto, 0, sizeof(proto));
        if (type == SPECTRAL_TYPE_FAMILIAR) proto.rank = (uint8_t)(CARD_RANK_JACK + pseudorandom_index(key, 3));
        else if (type == SPECTRAL_TYPE_GRIM) proto.rank = CARD_RANK_ACE;
        else proto.rank = (uint8_t)(CARD_RANK_2 + pseudorandom_index(key, 9));
        proto.suit = suits[pseudorandom_index(key, 4)];
        proto.enhancement = g_spectral_card_enhancements[pseudorandom_index("spe_card", (int)sizeof(g_spectral_card_enhancements))];
        add_hand_card(gs, &proto, res);
    }
}

void spectral_use(struct GameState *gs, int type, struct SpectralResult *res)
{
    memset(res, 0, sizeof(*res));
    res->create_joker_rarity = -1;

    switch (type)
    {
        case SPECTRAL_TYPE_FAMILIAR:
        case SPECTRAL_TYPE_GRIM:
        case SPECTRAL_TYPE_INCANTATION:
            use_destroy_and_create(gs, type, res);
            break;
        case SPECTRAL_TYPE_TALISMAN:
        case SPECTRAL_TYPE_DEJA_VU:
        case SPECTRAL_TYPE_TRANCE:
        case SPECTRAL_TYPE_MEDIUM:
        {
            static const uint8_t seals[] = { CARD_SEAL_GOLD, CARD_SEAL_RED, CARD_SEAL_BLUE, CARD_SEAL_PURPLE };
            int seal = type == SPECTRAL_TYPE_TALISMAN ? 0 : type == SPECTRAL_TYPE_DEJA_VU ? 1 : type == SPECTRAL_TYPE_TRANCE ? 2 : 3;
            first_selected(gs)->seal = seals[seal];
            spectral_unselect_hand(gs);
            break;
        }
        case SPECTRAL_TYPE_AURA:
            first_selected(gs)->edition = (uint8_t)spectral_poll_guaranteed_edition("aura");
            spectral_unselect_hand(gs);
            break;
        case SPECTRAL_TYPE_WRAITH:
            res->create_joker_rarity = JOKER_RARITY_RARE;
            gs->wealth = 0;
            break;
        case SPECTRAL_TYPE_SOUL:
            res->create_joker_rarity = JOKER_RARITY_LEGENDARY;
            break;
        case SPECTRAL_TYPE_SIGIL:
        {
            static const uint8_t suits[4] = { CARD_SUIT_SPADES, CARD_SUIT_HEARTS, CARD_SUIT_DIAMONDS, CARD_SUIT_CLUBS };
            int suit = suits[pseudorandom_index("sigil", 4)];
            for (int i = 0; i < gs->hand.card_count; i++) gs->hand.cards[i]->suit = (uint8_t)suit;
            break;
        }
        case SPECTRAL_TYPE_OUIJA:
        {
            int rank = CARD_RANK_2 + pseudorandom_index("ouija", CARD_RANK_COUNT);
            for (int i = 0; i < gs->hand.card_count; i++) gs->hand.cards[i]->rank = (uint8_t)rank;
            gs->run_hand_size_modifier -= 1;
            break;
        }
        case SPECTRAL_TYPE_ECTOPLASM:
        {
            int index = random_editionless_joker(gs, "ectoplasm");
            gs->jokers.jokers[index].edition = CARD_EDITION_NEGATIVE;
            gs->jokers.negative_count++;
            // vanilla ecto_minus: the n-th Ectoplasm removes n hand size
            gs->ectoplasm_uses++;
            gs->run_hand_size_modifier -= gs->ectoplasm_uses;
            break;
        }
        case SPECTRAL_TYPE_IMMOLATE:
        {
            struct Card *pool[MAX_CARDS];
            int order[MAX_CARDS];
            int count = joker_sorted_cards(gs, &gs->hand, pool);
            for (int i = 0; i < count; i++) order[i] = i;
            pseudoshuffle_int(order, count, pseudoseed("immolate"));
            int destroy = MIN(SPECTRAL_MAX_DESTROYED, count);
            for (int i = 0; i < destroy; i++) destroy_hand_card(gs, pool[order[i]], res);
            gs->wealth += 20;
            break;
        }
        case SPECTRAL_TYPE_ANKH:
        {
            int slots[MAX_JOKERS];
            for (int i = 0; i < gs->jokers.joker_count; i++) slots[i] = i;
            int chosen = joker_pick_slot("ankh_choice", &gs->jokers, slots, gs->jokers.joker_count);
            struct Joker copy = gs->jokers.jokers[chosen];
            copy.sort_id = seedrun_new_sort_id();
            keep_only_joker(gs, chosen);
            // the copy never keeps Negative
            if (copy.edition == CARD_EDITION_NEGATIVE) copy.edition = CARD_EDITION_BASE;
            // copy_card builds a new To Do List first, which draws a hand that the copy then overwrites
            if (copy.type == JOKER_TYPE_TO_DO_LIST) pseudoseed("to_do");
            if (gs->jokers.joker_count < MAX_JOKERS)
            {
                gs->jokers.jokers[gs->jokers.joker_count++] = copy;
                if (copy.type == JOKER_TYPE_CHAOS_THE_CLOWN && !copy.debuffed) shop_add_free_rerolls(gs, 1);
                joker_on_deck_change(gs, &copy, 1);
            }
            break;
        }
        case SPECTRAL_TYPE_HEX:
        {
            int index = random_editionless_joker(gs, "hex");
            gs->jokers.jokers[index].edition = CARD_EDITION_POLYCHROME;
            keep_only_joker(gs, index);
            break;
        }
        case SPECTRAL_TYPE_CRYPTID:
        {
            struct Card *source = first_selected(gs);
            spectral_unselect_hand(gs);
            add_hand_card(gs, source, res);
            add_hand_card(gs, source, res);
            break;
        }
        case SPECTRAL_TYPE_BLACK_HOLE:
            res->level_up_all_hands = true;
            break;
    }
}

int spectral_poll_guaranteed_edition(const char *key)
{
    double poll = pseudorandom(key);
    if (poll > 1.0 - 0.006 * 25) return CARD_EDITION_POLYCHROME;
    if (poll > 1.0 - 0.02 * 25) return CARD_EDITION_HOLOGRAPHIC;
    return CARD_EDITION_FOIL;
}

int spectral_roll_hidden(bool soul_allowed, bool black_hole_allowed)
{
    int type = -1;
    const struct ChallengeDef *ch = challenge_active();
    if (challenge_is_banned(ch, CH_BAN_SPECTRAL, SPECTRAL_TYPE_SOUL)) soul_allowed = false;
    if (challenge_is_banned(ch, CH_BAN_SPECTRAL, SPECTRAL_TYPE_BLACK_HOLE)) black_hole_allowed = false;
    if (soul_allowed && rng_chance(RNG_STREAM_BOOSTER, 3, 1000)) type = SPECTRAL_TYPE_SOUL;
    if (black_hole_allowed && rng_chance(RNG_STREAM_BOOSTER, 3, 1000)) type = SPECTRAL_TYPE_BLACK_HOLE;
    return type;
}

int spectral_pick_pack_type(const int excluded[], int excluded_count)
{
    int hidden = spectral_roll_hidden(true, true);
    if (hidden >= 0) return hidden;
    return spectral_pick_type(excluded, excluded_count);
}

int spectral_pick_type(const int excluded[], int excluded_count)
{
    int pool[SPECTRAL_TYPE_POOL_COUNT];
    int count = 0;
    for (int type = 0; type < SPECTRAL_TYPE_POOL_COUNT; type++)
    {
        bool skip = challenge_is_banned(challenge_active(), CH_BAN_SPECTRAL, type);
        for (int j = 0; j < excluded_count; j++) skip = skip || excluded[j] == type;
        if (!skip) pool[count++] = type;
    }

    if (count == 0) return rng_range(RNG_STREAM_BOOSTER, 0, SPECTRAL_TYPE_POOL_COUNT - 1);
    return pool[rng_range(RNG_STREAM_BOOSTER, 0, count - 1)];
}
