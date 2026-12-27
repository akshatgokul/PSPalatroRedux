// tests/test_s1a.c -- S1 Joker, hand and boss fixes (docs/plan/S1.md groups 3 and 4).
// Expected values: tools/oracle/s1a_cases.lua, which plays the same cases in the unmodified 1.0.1o.

#include "tests.h"
#include <stdarg.h>
#include <stdlib.h>
#include "../src/global.h"
#include "../src/core/save.h"
#include "../src/core/jokers.h"
#include "../src/core/blinds.h"
#include "../src/core/hands.h"
#include "../src/core/stakes.h"
#include "../src/core/decks.h"
#include "../src/core/challenges.h"
#include "../src/core/seedrun.h"
#include "../src/core/spectral.h"

extern int g_automated_event_stack_pos;

static struct GameState *const g = &g_game_state;
static struct Card *h[8];   // the hand in the order it was written, not in its sorted order

static void run_events(void)
{
    int step = 0;
    while (g_automated_event_stack_pos >= 0 && step++ < 400000) automated_event_run();
    TEST_ASSERT(step < 400000);
}

static void reset(void)
{
    memset(g, 0, sizeof(*g));
    event_init();
    automated_event_clear();
}

// A run on its blind screen; the jokers of the case are added next, then enter()
static void begin_seed(const char *seed, int blind)
{
    TEST_CASE();
    reset();
    game_new_run(DECK_RED, STAKE_WHITE, seed);
    g->wealth = 4;
    g->blind = blind == GAME_BLIND_SMALL ? 0 : blind == GAME_BLIND_LARGE ? 1 : 2;
    g->current_blinds[g->blind] = g_blind_types[blind];
}

static void begin(int blind) { begin_seed("ABCD1234", blind); }

static void begin_challenge(const char *id, int blind)
{
    TEST_CASE();
    reset();
    int i = 0;
    while (i < CHALLENGE_COUNT && strcmp(g_challenges[i].id, id) != 0) i++;
    game_new_challenge_run_with_seed(i, "ABCD1234");
    g->wealth = 4;
    g->blind = blind == GAME_BLIND_SMALL ? 0 : 2;
    g->current_blinds[g->blind] = g_blind_types[blind];
}

static struct Joker *own_joker(int type, int edition)
{
    struct Joker j;
    memset(&j, 0, sizeof(j));
    j.type = (uint8_t)type;
    j.edition = (uint8_t)edition;
    game_add_joker(&j);
    run_events();
    return &g->jokers.jokers[g->jokers.joker_count - 1];
}

static struct Joker *own(int type) { return own_joker(type, CARD_EDITION_BASE); }

static void own_all(int count, ...)
{
    va_list types;
    va_start(types, count);
    while (count-- > 0) own(va_arg(types, int));
    va_end(types);
}

static struct Joker *J(int i) { return &g->jokers.jokers[i]; }

static void refresh_card(struct Card *c)
{
    blind_debuff_card(g, c, game_util_has_joker_type(JOKER_TYPE_SMEARED_JOKER), game_util_has_joker_type(JOKER_TYPE_PAREIDOLIA));
}

// "S_K", "H_T+glass+Red": the names of the oracle script
static void modify(struct Card *c, const char *spec)
{
    static const char suits[] = "HCDS", ranks[] = "23456789TJQKA";
    static const char *const enhancements[] = { "", "bonus", "mult", "wild", "glass", "steel", "stone", "gold", "lucky" };
    static const char *const seals[] = { "", "Gold", "Red", "Blue", "Purple" };
    char word[16];
    c->suit = (uint8_t)(strchr(suits, spec[0]) - suits);
    c->rank = (uint8_t)(strchr(ranks, spec[2]) - ranks);
    c->enhancement = c->edition = c->seal = 0;
    for (spec += 3; *spec == '+'; spec += 1 + strlen(word))
    {
        size_t n = strcspn(spec + 1, "+ ");
        memcpy(word, spec + 1, n);
        word[n] = '\0';
        for (int i = 1; i < 9; i++) if (strcmp(word, enhancements[i]) == 0) c->enhancement = (uint8_t)i;
        for (int i = 1; i < 5; i++) if (strcmp(word, seals[i]) == 0) c->seal = (uint8_t)i;
    }
}

// Starts the blind and turns the 8 cards dealt into the ones named; the rest of the hand is filled as in the script
static void enter_keep_target(const char *cards)
{
    static const char *const rest[8] = { "S_2", "H_3", "C_4", "D_5", "C_7", "D_8", "S_9", "C_T" };
    automated_event_set(AUTOMATED_EVENT_SELECT_BLIND, 0);
    run_events();
    if (cards == NULL) return;
    for (int i = 0; i < 8 && i < g->hand.card_count; i++)
    {
        h[i] = g->hand.cards[i];
        modify(h[i], *cards ? cards : rest[i]);
        refresh_card(h[i]);
        cards += strcspn(cards, " ");
        cards += *cards == ' ';
    }
    game_sort_hand();
}

static void enter(const char *cards)
{
    enter_keep_target(cards);
    g->current_blinds[g->blind].mult = 1e6f;
}

static void pick(int count)
{
    g->selected_cards_count = 0;
    for (int i = 0; i < count; i++) h[i]->selected = true;
    for (int i = 0; i < g->hand.card_count; i++) g->selected_cards_count += g->hand.cards[i]->selected;
}

// Plays the first `count` cards; the hand's score
static double play(int count)
{
    double before = g->score;
    pick(count);
    if (g->current_hands > 0) g->current_hands--;   // game_input.c does it with the button
    automated_event_set(AUTOMATED_EVENT_SCORE, 0);
    run_events();
    return g->score - before;
}

static void discard(int count)
{
    pick(count);
    automated_event_set(AUTOMATED_EVENT_DISCARD, 0);
    run_events();
}

static void use(enum ItemType set, int type, int count)
{
    struct ConsumableItem *item = &g->consumables.items[g->consumables.item_count++];
    memset(item, 0, sizeof(*item));
    item->type = set;
    if (set == ITEM_TYPE_TAROT) item->tarot.type = (uint8_t)type;
    else item->spectral.type = (uint8_t)type;
    pick(count);
    g->highlighted_item = g->consumables.item_count - 1;
    g->input_focused_zone = INPUT_FOCUSED_ZONE_CONSUMABLES;
    automated_event_set(AUTOMATED_EVENT_USE_TAROT, 0);     // Spectrals share it
    run_events();
}

static void tarot(int type, int count) { use(ITEM_TYPE_TAROT, type, count); }
static void spectral(int type) { use(ITEM_TYPE_SPECTRAL, type, 0); }

static double x_mult(int i) { return J(i)->param1 / 100.0; }

static void sell(int i)
{
    g->highlighted_item = i;
    g->input_focused_zone = INPUT_FOCUSED_ZONE_JOKERS;
    automated_event_set(AUTOMATED_EVENT_SELL_JOKER, 0);
    run_events();
}

#define ROUND(hands, discards, cards) do { \
    TEST_ASSERT_EQ_INT(g->current_hands, hands); \
    TEST_ASSERT_EQ_INT(g->current_discards, discards); \
    TEST_ASSERT_EQ_INT(g->hand.card_count, cards); } while (0)

static bool row_is(int count, ...)
{
    va_list types;
    bool same = g->jokers.joker_count == count;
    va_start(types, count);
    for (int i = 0; i < count; i++) same = va_arg(types, int) == J(i)->type && same;
    va_end(types);
    for (int i = 0; !same && i < g->jokers.joker_count; i++) printf("  joker %d: %s\n", i, g_joker_types[J(i)->type].name);
    return same;
}

// ---------- Group 3: Jokers ----------

static void t_debuffed_face(void)   // T-S1-015, card.lua:964 is_face
{
    begin(GAME_BLIND_PLANT);
    own(JOKER_TYPE_RIDE_THE_BUS);
    enter("S_J");
    TEST_ASSERT_EQ_DBL(play(1), 10, 0);
    TEST_ASSERT_EQ_INT(J(0)->param1, 1);

    begin(GAME_BLIND_CLUB);
    own(JOKER_TYPE_PHOTOGRAPH);
    enter("C_K H_K");
    TEST_ASSERT_EQ_DBL(play(2), 80, 0);

    begin(GAME_BLIND_PLANT);
    own(JOKER_TYPE_MIDAS_MASK);
    enter("S_J");
    play(1);
    TEST_ASSERT_EQ_INT(h[0]->enhancement, CARD_ENHANCEMENT_NONE);

    begin(GAME_BLIND_CLUB);
    own(JOKER_TYPE_FACELESS_JOKER);
    enter("C_K H_Q S_J");
    g->wealth = 0;
    discard(3);
    TEST_ASSERT_EQ_INT(g->wealth, 0);

    begin(GAME_BLIND_PLANT);
    own(JOKER_TYPE_CANIO);
    enter("S_J");
    tarot(TAROT_TYPE_HANGED_MAN, 1);
    TEST_ASSERT_EQ_DBL(x_mult(0), 1, 0);
}

static void t_debuffed_wild_blackboard(void)    // T-S1-016, card.lua:3732
{
    begin(GAME_BLIND_WINDOW);
    own(JOKER_TYPE_BLACKBOARD);
    enter("S_7 S_2 S_3 S_4 S_5 C_9 C_J D_8+wild");
    TEST_ASSERT_EQ_DBL(play(1), 12, 0);

    begin(GAME_BLIND_CLUB);
    own(JOKER_TYPE_BLACKBOARD);
    enter("S_7 S_2 S_3 S_4 S_5 S_9 C_J C_8+wild");
    TEST_ASSERT_EQ_DBL(play(1), 36, 0);
}

static void t_changed_cards_recheck(void)   // T-S1-017, card.lua:404, 535
{
    begin(GAME_BLIND_WINDOW);
    enter("S_K");
    tarot(TAROT_TYPE_STAR, 1);
    TEST_ASSERT(h[0]->debuffed);

    begin(GAME_BLIND_PLANT);
    enter("S_K");
    tarot(TAROT_TYPE_TOWER, 1);
    TEST_ASSERT(!h[0]->debuffed);

    begin(GAME_BLIND_PLANT);
    enter("S_2");
    spectral(SPECTRAL_TYPE_FAMILIAR);
    int faces = 0;
    for (int i = 0; i < g->hand.card_count; i++)
        if (joker_card_is_face(g->hand.cards[i], false)) faces += g->hand.cards[i]->debuffed ? 1 : 100;
    TEST_ASSERT_EQ_INT(faces, 3);

    begin(GAME_BLIND_PLANT);
    own(JOKER_TYPE_VAMPIRE);
    enter("S_K+stone");
    TEST_ASSERT_EQ_DBL(play(1), 5, 0);
    TEST_ASSERT(h[0]->debuffed);
    TEST_ASSERT_EQ_DBL(x_mult(0), 1.1, 1e-9);
}

static void t_new_ability_clears_flags(void)    // T-S1-018, card.lua:350 set_ability builds a new ability table
{
    begin(GAME_BLIND_PILLAR);
    enter("S_K");
    h[0]->played_this_ante = true;
    refresh_card(h[0]);
    TEST_ASSERT(h[0]->debuffed);
    tarot(TAROT_TYPE_CHARIOT, 1);
    TEST_ASSERT(!h[0]->debuffed && !h[0]->played_this_ante);

    begin(GAME_BLIND_SMALL);
    enter("S_K");
    h[0]->perma_debuff = h[0]->debuffed = true;
    tarot(TAROT_TYPE_CHARIOT, 1);
    TEST_ASSERT(!h[0]->debuffed && !h[0]->perma_debuff);
}

static void t_vampire_once_per_card(void)   // T-S1-019, card.lua:3467 vampired
{
    begin(GAME_BLIND_SMALL);
    own_all(3, JOKER_TYPE_VAMPIRE, JOKER_TYPE_MIDAS_MASK, JOKER_TYPE_VAMPIRE);
    enter("S_K+mult");
    TEST_ASSERT_EQ_DBL(play(1), 16, 0);
    TEST_ASSERT_EQ_DBL(x_mult(0), 1.1, 1e-9);
    TEST_ASSERT_EQ_DBL(x_mult(2), 1, 0);
    TEST_ASSERT_EQ_INT(h[0]->enhancement, CARD_ENHANCEMENT_GOLD);
}

static void t_hand_judged_once(void)    // T-S1-020, state_events.lua:590 poker_hands is taken before Vampire
{
    begin(GAME_BLIND_SMALL);
    own_all(3, JOKER_TYPE_VAMPIRE, JOKER_TYPE_DROLL_JOKER, JOKER_TYPE_THE_TRIBE);
    enter("H_2 H_4 H_6 H_8 S_T+wild C_3 C_5 D_7");
    TEST_ASSERT_EQ_DBL(play(5), 1872, 0);
}

static void t_tallies_before_vampire(void)  // T-S1-021, card.lua:4236 the tallies are of the last frame
{
    begin(GAME_BLIND_SMALL);
    own_all(2, JOKER_TYPE_VAMPIRE, JOKER_TYPE_DRIVERS_LICENSE);
    enter("S_K+mult");
    for (int i = 0; i < 15; i++) g->current_deck.cards[i]->enhancement = CARD_ENHANCEMENT_BONUS;
    TEST_ASSERT_EQ_DBL(play(1), 49, 0);

    begin(GAME_BLIND_SMALL);
    own_all(2, JOKER_TYPE_VAMPIRE, JOKER_TYPE_STEEL_JOKER);
    enter("S_K+steel");
    TEST_ASSERT_EQ_DBL(play(1), 19, 0);

    begin(GAME_BLIND_SMALL);
    own_all(2, JOKER_TYPE_VAMPIRE, JOKER_TYPE_STONE_JOKER);
    enter("S_K+stone");
    TEST_ASSERT_EQ_DBL(play(1), 44, 0);
}

static void t_stencil(void)     // T-S1-022, card.lua:4231
{
    static const int score[4] = { 0, 60, 300, 1500 };
    for (int n = 1; n <= 3; n++)
    {
        begin(GAME_BLIND_SMALL);
        for (int i = 0; i < n; i++) own(JOKER_TYPE_JOKER_STENCIL);
        enter("S_7");
        char hint[64];
        game_util_get_joker_hint_value(J(0), hint);
        TEST_ASSERT(strstr(hint, "5") != NULL);     // 5 slots, none taken by another Joker
        TEST_ASSERT_EQ_DBL(play(1), score[n], 0);
    }
    begin(GAME_BLIND_SMALL);
    own_all(5, JOKER_TYPE_JOKER_STENCIL, JOKER_TYPE_JOKER_STENCIL, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_EGG);
    enter("S_7");
    TEST_ASSERT_EQ_DBL(play(1), 48, 0);
}

static void t_copied_swashbuckler(void)     // T-S1-023, card.lua:4247 the copied Joker's own total
{
    begin(GAME_BLIND_SMALL);
    own_all(3, JOKER_TYPE_BLUEPRINT, JOKER_TYPE_SWASHBUCKLER, JOKER_TYPE_EGG);
    enter("S_7");
    TEST_ASSERT_EQ_DBL(play(1), 180, 0);

    begin(GAME_BLIND_SMALL);
    own_all(3, JOKER_TYPE_SWASHBUCKLER, JOKER_TYPE_BRAINSTORM, JOKER_TYPE_EGG);
    enter("S_7");
    TEST_ASSERT_EQ_DBL(play(1), 180, 0);
}

static void t_red_card(void)    // T-S1-024, card.lua:4058
{
    begin(GAME_BLIND_SMALL);
    own_all(2, JOKER_TYPE_BLUEPRINT, JOKER_TYPE_RED_CARD);
    enter("S_7");
    J(1)->param1 = 6;
    TEST_ASSERT_EQ_DBL(play(1), 156, 0);
}

static void t_erosion_challenge(void)   // T-S1-025, game.lua:2407 starting_deck_size
{
    begin_challenge("c_mad_world_1", GAME_BLIND_SMALL);
    enter("S_7");
    own(JOKER_TYPE_EROSION);
    TEST_ASSERT_EQ_INT(g->full_deck.card_count, 32);
    TEST_ASSERT_EQ_DBL(play(1), 12, 0);
}

static void t_certificate_hologram(void)    // T-S1-026, card.lua:2403
{
    begin(GAME_BLIND_SMALL);
    own_all(2, JOKER_TYPE_CERTIFICATE, JOKER_TYPE_HOLOGRAM);
    enter(NULL);
    TEST_ASSERT_EQ_DBL(x_mult(1), 1.25, 1e-9);
    TEST_ASSERT_EQ_INT(g->hand.card_count, 9);

    begin(GAME_BLIND_SMALL);
    own_all(3, JOKER_TYPE_BLUEPRINT, JOKER_TYPE_CERTIFICATE, JOKER_TYPE_HOLOGRAM);
    enter(NULL);
    TEST_ASSERT_EQ_DBL(x_mult(2), 1.5, 1e-9);
    TEST_ASSERT_EQ_INT(g->hand.card_count, 10);
}

static void t_glass_joker(void)     // T-S1-027, card.lua:1370 the Jokers are told before the cards shatter
{
    static const int types[4] = { SPECTRAL_TYPE_FAMILIAR, SPECTRAL_TYPE_GRIM, SPECTRAL_TYPE_INCANTATION, SPECTRAL_TYPE_IMMOLATE };
    for (int k = 0; k < 4; k++)
    {
        begin(GAME_BLIND_SMALL);
        own(JOKER_TYPE_GLASS_JOKER);
        enter("");
        for (int i = 0; i < 8; i++) h[i]->enhancement = CARD_ENHANCEMENT_GLASS;
        spectral(types[k]);
        TEST_ASSERT_EQ_DBL(x_mult(0), 1, 0);
    }

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_GLASS_JOKER);
    enter("S_K+glass S_Q+glass");
    tarot(TAROT_TYPE_HANGED_MAN, 2);
    TEST_ASSERT_EQ_DBL(x_mult(0), 2.5, 1e-9);

    begin(GAME_BLIND_SMALL);
    own_all(2, JOKER_TYPE_GLASS_JOKER, JOKER_TYPE_TRADING_CARD);
    enter("S_K+glass");
    discard(1);
    TEST_ASSERT_EQ_DBL(x_mult(0), 1.75, 1e-9);
}

static void t_burglar(void)     // T-S1-028, state_events.lua:290-330 the boss comes before the Jokers
{
    static const struct { int blind, jokers[2], sell, hands, discards; } cases[] =
    {
        { GAME_BLIND_SMALL,  { JOKER_TYPE_BURGLAR, -1 }, -1, 7, 0 },
        { GAME_BLIND_SMALL,  { JOKER_TYPE_BLUEPRINT, JOKER_TYPE_BURGLAR }, -1, 10, 0 },
        { GAME_BLIND_NEEDLE, { JOKER_TYPE_BURGLAR, -1 }, -1, 4, 0 },
        { GAME_BLIND_NEEDLE, { JOKER_TYPE_BLUEPRINT, JOKER_TYPE_BURGLAR }, -1, 7, 0 },
        { GAME_BLIND_WATER,  { JOKER_TYPE_BURGLAR, -1 }, -1, 7, 0 },
        { GAME_BLIND_WATER,  { JOKER_TYPE_BURGLAR, JOKER_TYPE_LUCHADOR }, 1, 7, 4 },
        { GAME_BLIND_NEEDLE, { JOKER_TYPE_BURGLAR, JOKER_TYPE_LUCHADOR }, 1, 7, 0 },
        { GAME_BLIND_WATER,  { JOKER_TYPE_BURGLAR, JOKER_TYPE_CHICOT }, -1, 7, 4 },
        { GAME_BLIND_WATER,  { JOKER_TYPE_CHICOT, JOKER_TYPE_BURGLAR }, -1, 7, 4 },
        { GAME_BLIND_NEEDLE, { JOKER_TYPE_CHICOT, JOKER_TYPE_BURGLAR }, -1, 7, 0 },
    };
    for (int i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
    {
        begin(cases[i].blind);
        for (int k = 0; k < 2; k++) if (cases[i].jokers[k] >= 0) own(cases[i].jokers[k]);
        enter(NULL);
        if (cases[i].sell >= 0) sell(cases[i].sell);
        ROUND(cases[i].hands, cases[i].discards, 8);
    }

    begin(GAME_BLIND_NEEDLE);
    own(JOKER_TYPE_TROUBADOUR);
    enter(NULL);
    ROUND(1, 4, 10);
}

static void t_round_start_continue(void)    // T-S1-028: the checkpoint is taken after the select-blind Jokers
{
    static const int blinds[4] = { GAME_BLIND_NEEDLE, GAME_BLIND_WATER, GAME_BLIND_AMBER_ACORN, GAME_BLIND_MANACLE };
    for (int b = 0; b < 4; b++)
    {
        begin(blinds[b]);
        own_all(4, JOKER_TYPE_BURGLAR, JOKER_TYPE_CHICOT, JOKER_TYPE_CERTIFICATE, JOKER_TYPE_RIFF_RAFF);
        enter_keep_target(NULL);
        int hands = g->current_hands, discards = g->current_discards, cards = g->hand.card_count, jokers = g->jokers.joker_count;
        int types[MAX_JOKERS], ranks[16], sort_ids[MAX_JOKERS];
        for (int i = 0; i < jokers; i++) { types[i] = J(i)->type; sort_ids[i] = J(i)->sort_id; }
        for (int i = 0; i < cards; i++) ranks[i] = g->hand.cards[i]->rank * 4 + g->hand.cards[i]->suit;
        automated_event_clear();
        TEST_ASSERT(game_continue_run());
        run_events();
        ROUND(hands, discards, cards);
        TEST_ASSERT_EQ_INT(g->jokers.joker_count, jokers);
        for (int i = 0; i < jokers; i++) TEST_ASSERT(J(i)->type == types[i] && J(i)->sort_id == sort_ids[i]);
        for (int i = 0; i < cards; i++) TEST_ASSERT_EQ_INT(g->hand.cards[i]->rank * 4 + g->hand.cards[i]->suit, ranks[i]);
    }
}

static void t_sliced_jokers_stay(void)      // T-S1-029, card.lua:2577 getting_sliced
{
    static const struct { int victim, hands, discards; } eaten[] = {
        { JOKER_TYPE_TROUBADOUR, 3, 4 }, { JOKER_TYPE_DRUNKARD, 4, 4 }, { JOKER_TYPE_BURGLAR, 4, 4 } };
    for (int i = 0; i < 3; i++)
    {
        begin(GAME_BLIND_SMALL);
        own_all(2, JOKER_TYPE_CEREMONIAL_DAGGER, eaten[i].victim);
        enter(NULL);
        TEST_ASSERT(row_is(1, JOKER_TYPE_CEREMONIAL_DAGGER));
        ROUND(eaten[i].hands, eaten[i].discards, 8);
    }

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_MADNESS);
    own(JOKER_TYPE_CEREMONIAL_DAGGER)->eternal = true;
    own_all(2, JOKER_TYPE_JOKER, JOKER_TYPE_EGG);
    enter(NULL);
    TEST_ASSERT(row_is(2, JOKER_TYPE_MADNESS, JOKER_TYPE_CEREMONIAL_DAGGER));
    TEST_ASSERT_EQ_INT(J(1)->param1, 2);
}

static void t_riff_raff_room(void)      // T-S1-030, card.lua:2519 joker_buffer
{
    begin(GAME_BLIND_SMALL);
    own_all(4, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_RIFF_RAFF, JOKER_TYPE_CEREMONIAL_DAGGER);
    own_joker(JOKER_TYPE_JOKER, CARD_EDITION_NEGATIVE);
    enter(NULL);
    TEST_ASSERT_EQ_INT(g->jokers.joker_count, 5);
    TEST_ASSERT_EQ_INT(g->jokers.negative_count, 0);

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_CEREMONIAL_DAGGER);
    own_joker(JOKER_TYPE_JOKER, CARD_EDITION_NEGATIVE);
    own_all(4, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_RIFF_RAFF);
    enter(NULL);
    TEST_ASSERT(row_is(6, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_RIFF_RAFF, JOKER_TYPE_ABSTRACT_JOKER));

    begin(GAME_BLIND_SMALL);
    own_all(5, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_JOKER, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_RIFF_RAFF);
    enter(NULL);
    TEST_ASSERT_EQ_INT(g->jokers.joker_count, 5);

    begin(GAME_BLIND_SMALL);
    own_all(5, JOKER_TYPE_MADNESS, JOKER_TYPE_JOKER, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_RIFF_RAFF);
    for (int i = 2; i < 5; i++) J(i)->eternal = true;
    enter(NULL);
    TEST_ASSERT_EQ_INT(g->jokers.joker_count, 4);

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_CEREMONIAL_DAGGER);
    own_joker(JOKER_TYPE_JOKER, CARD_EDITION_NEGATIVE);
    own(JOKER_TYPE_CEREMONIAL_DAGGER);
    own_joker(JOKER_TYPE_JOKER, CARD_EDITION_NEGATIVE);
    own_all(3, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_RIFF_RAFF);
    enter(NULL);
    TEST_ASSERT(row_is(7, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_EGG, JOKER_TYPE_EGG, JOKER_TYPE_RIFF_RAFF,
                       JOKER_TYPE_ABSTRACT_JOKER, JOKER_TYPE_SUPERPOSITION));
}

static void t_showman_riff_raff(void)   // T-S1-031, common_events.lua:1990 Showman lifts used_jokers
{
    static const struct { const char *seed; int index; } cases[] = { { "SHOW58", 4 }, { "SHOW102", 3 }, { "SHOW125", 4 } };
    for (int i = 0; i < 3; i++)
    {
        begin_seed(cases[i].seed, GAME_BLIND_SMALL);
        own_all(4, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_JOKER, JOKER_TYPE_RIFF_RAFF, JOKER_TYPE_SHOWMAN);
        enter(NULL);
        TEST_ASSERT_EQ_INT(g->jokers.joker_count, 5);
        TEST_ASSERT_EQ_INT(J(cases[i].index)->type, JOKER_TYPE_JOKER);
    }
}

static void t_sold_copies(void)     // T-S1-032, card.lua:2331
{
    begin(GAME_BLIND_WALL);
    own_all(2, JOKER_TYPE_BLUEPRINT, JOKER_TYPE_LUCHADOR);
    enter(NULL);
    sell(0);
    TEST_ASSERT(g->blind_state.disabled);

    begin(GAME_BLIND_WALL);
    own_all(2, JOKER_TYPE_LUCHADOR, JOKER_TYPE_BRAINSTORM);
    enter(NULL);
    sell(1);
    TEST_ASSERT(g->blind_state.disabled);

    begin(GAME_BLIND_SMALL);
    own_all(2, JOKER_TYPE_BLUEPRINT, JOKER_TYPE_DIET_COLA);
    enter(NULL);
    int tags = g->active_tag_count;
    sell(0);
    TEST_ASSERT_EQ_INT(g->active_tag_count, tags + 1);
    TEST_ASSERT(row_is(1, JOKER_TYPE_DIET_COLA));
}

static void t_discard_jokers(void)      // T-S1-033, card.lua:595, 654 ease_discard
{
    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_DRUNKARD);
    enter(NULL);
    sell(0);
    ROUND(4, 4, 8);

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_MERRY_ANDY);
    enter(NULL);
    TEST_ASSERT_EQ_INT(g->current_discards, 7);
    sell(0);
    TEST_ASSERT_EQ_INT(g->current_discards, 4);

    begin(GAME_BLIND_SMALL);
    enter(NULL);
    own(JOKER_TYPE_DRUNKARD);
    TEST_ASSERT_EQ_INT(g->current_discards, 5);

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_MERRY_ANDY);
    enter(NULL);
    g->current_discards = 1;
    sell(0);
    TEST_ASSERT_EQ_INT(g->current_discards, 0);

    begin(GAME_BLIND_WATER);
    own_all(2, JOKER_TYPE_DRUNKARD, JOKER_TYPE_LUCHADOR);
    enter(NULL);
    sell(0);
    TEST_ASSERT_EQ_INT(g->current_discards, 0);
    sell(0);
    TEST_ASSERT_EQ_INT(g->current_discards, 5);

    begin(GAME_BLIND_WATER);
    own_all(3, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_DRUNKARD, JOKER_TYPE_CHICOT);
    enter(NULL);
    ROUND(4, 5, 8);

    for (int perish = 0; perish < 2; perish++)      // Delayed Gratification counts what is left when the round ends
    {
        begin(GAME_BLIND_SMALL);
        own_all(2, JOKER_TYPE_DRUNKARD, JOKER_TYPE_DELAYED_GRAT);
        J(0)->perishable = perish;
        J(0)->perish_tally = 1;
        enter_keep_target("S_7");
        g->wealth = 0;
        g->score = 1e6;
        play(1);
        TEST_ASSERT_EQ_INT(g->current_discards, perish ? 4 : 5);
        TEST_ASSERT_EQ_INT(g->cash_out_value, perish ? 14 : 16);
    }

    begin(GAME_BLIND_CRIMSON_HEART);
    own_all(2, JOKER_TYPE_DRUNKARD, JOKER_TYPE_MERRY_ANDY);
    enter(NULL);
    for (int i = 0; i < 4; i++)     // one of the two is debuffed at a time
    {
        TEST_ASSERT(J(0)->debuffed != J(1)->debuffed);
        TEST_ASSERT_EQ_INT(g->current_discards, J(0)->debuffed ? 7 : 5);
        h[0] = g->hand.cards[0];
        play(1);
    }
}

static void t_hand_size_draws(void)     // T-S1-034, cardarea.lua:47
{
    static const struct { int joker, cards; } sold[] = { { JOKER_TYPE_STUNTMAN, 8 }, { JOKER_TYPE_TROUBADOUR, 10 }, { JOKER_TYPE_TURTLE_BEAN, 13 } };
    for (int i = 0; i < 3; i++)
    {
        begin(GAME_BLIND_SMALL);
        own(sold[i].joker);
        enter(NULL);
        sell(0);
        TEST_ASSERT_EQ_INT(g->hand.card_count, sold[i].cards);
        TEST_ASSERT_EQ_INT(game_util_get_hand_size(), 8);
    }

    begin(GAME_BLIND_MANACLE);
    own(JOKER_TYPE_LUCHADOR);
    enter(NULL);
    TEST_ASSERT_EQ_INT(g->hand.card_count, 7);
    sell(0);
    TEST_ASSERT_EQ_INT(g->hand.card_count, 9);
    TEST_ASSERT_EQ_INT(game_util_get_hand_size(), 8);

    // Crimson Heart cures Juggler (+1 card) while it debuffs Stuntman (+2)
    begin(GAME_BLIND_CRIMSON_HEART);
    own_all(2, JOKER_TYPE_JUGGLER, JOKER_TYPE_STUNTMAN);
    enter(NULL);
    TEST_ASSERT(J(1)->debuffed);
    static const int cards[4] = { 9, 9, 11, 10 };
    for (int i = 0; i < 4; i++)
    {
        TEST_ASSERT_EQ_INT(g->hand.card_count, cards[i]);
        h[0] = g->hand.cards[0];
        if (i < 3) play(1);
        g->current_blinds[2].mult = 1e6f;
    }

    // Hex destroys Stuntman while its card is being used: no draw then
    begin_seed("B", GAME_BLIND_SMALL);
    own_all(2, JOKER_TYPE_STUNTMAN, JOKER_TYPE_EGG);
    enter(NULL);
    spectral(SPECTRAL_TYPE_HEX);
    TEST_ASSERT(row_is(1, JOKER_TYPE_EGG));
    TEST_ASSERT_EQ_INT(game_util_get_hand_size(), 8);
    TEST_ASSERT_EQ_INT(g->hand.card_count, 6);
}

static void t_luxury_tax(void)      // T-S1-035, cardarea.lua:299
{
    static const int size[][2] = { { -6, 12 }, { -5, 11 }, { -1, 11 }, { 0, 10 }, { 4, 10 }, { 5, 9 }, { 9, 9 }, { 10, 8 } };
    for (int i = 0; i < 8; i++)
    {
        begin_challenge("c_luxury_1", GAME_BLIND_SMALL);
        g->wealth = size[i][0];
        enter(NULL);
        TEST_ASSERT_EQ_INT(game_util_get_hand_size(), size[i][1]);
        TEST_ASSERT_EQ_INT(g->hand.card_count, size[i][1]);
    }
}

static void t_acorn_pinned(void)    // T-S1-042, cardarea.lua:528 pinned Jokers sort first
{
    for (int pinned = 0; pinned < 2; pinned++)
    {
        begin(GAME_BLIND_AMBER_ACORN);
        own_all(5, JOKER_TYPE_JOKER, JOKER_TYPE_EGG, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_JOLLY_JOKER, JOKER_TYPE_ZANY_JOKER);
        J(2)->eternal = true;
        if (pinned)     // the game keeps it leftmost from the start
        {
            struct Joker dagger = *J(2);
            dagger.pinned = true;
            *J(2) = *J(1);
            *J(1) = *J(0);
            *J(0) = dagger;
        }
        enter(NULL);
        if (pinned) TEST_ASSERT(row_is(4, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_EGG, JOKER_TYPE_ZANY_JOKER, JOKER_TYPE_JOLLY_JOKER));
        else TEST_ASSERT(row_is(4, JOKER_TYPE_EGG, JOKER_TYPE_JOKER, JOKER_TYPE_ZANY_JOKER, JOKER_TYPE_CEREMONIAL_DAGGER));
    }

    begin(GAME_BLIND_AMBER_ACORN);  // shuffled after Riff-raff, whose Jokers stay face up
    own_all(4, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_JOKER, JOKER_TYPE_RIFF_RAFF, JOKER_TYPE_EGG);
    enter(NULL);
    TEST_ASSERT(row_is(5, JOKER_TYPE_CEREMONIAL_DAGGER, JOKER_TYPE_SUPERPOSITION, JOKER_TYPE_RIFF_RAFF, JOKER_TYPE_EGG, JOKER_TYPE_ABSTRACT_JOKER));
    for (int i = 0; i < 5; i++) TEST_ASSERT(J(i)->face_down == (i == 0 || i == 2 || i == 3));
}

static void t_hex_on_pareidolia(void)   // T-S1-043, card.lua:612 remove_from_deck rechecks the debuffs
{
    static const struct { const char *seed; int spectral; bool pareidolia; } cases[] =
    {
        { "A", SPECTRAL_TYPE_HEX, false }, { "F", SPECTRAL_TYPE_HEX, true }, { "D", SPECTRAL_TYPE_ANKH, false },
    };
    for (int i = 0; i < 3; i++)
    {
        begin_seed(cases[i].seed, GAME_BLIND_PLANT);
        own_all(2, JOKER_TYPE_PAREIDOLIA, JOKER_TYPE_JOKER);
        enter("S_2");
        TEST_ASSERT(h[0]->debuffed);
        spectral(cases[i].spectral);
        TEST_ASSERT_EQ_INT(J(0)->type, cases[i].pareidolia ? JOKER_TYPE_PAREIDOLIA : JOKER_TYPE_JOKER);
        TEST_ASSERT(h[0]->debuffed == cases[i].pareidolia);
    }
}

// ---------- Group 4: Hands, cards and bosses ----------

static void t_debuffed_wild_flush(void)     // T-S1-047, card.lua:4054 is_suit(flush_calc)
{
    for (int smeared = 0; smeared < 2; smeared++)
    {
        begin(GAME_BLIND_GOAD);
        if (smeared) own(JOKER_TYPE_SMEARED_JOKER);
        enter("H_2 H_4 H_6 H_8 S_T+wild C_3 C_5 D_7");
        play(5);
        TEST_ASSERT_EQ_INT(g->poker_hands_played_this_round[GAME_POKER_HAND_HIGH_CARD], 1);

        begin(GAME_BLIND_WINDOW);
        if (smeared) own(JOKER_TYPE_SMEARED_JOKER);
        enter("H_2 H_4 H_6 H_8 D_T+wild C_3 C_5 D_7");
        play(5);
        TEST_ASSERT_EQ_INT(g->poker_hands_played_this_round[smeared ? GAME_POKER_HAND_FLUSH : GAME_POKER_HAND_HIGH_CARD], 1);
    }
}

static void t_score_floored(void)       // T-S1-048, state_events.lua:976 math.floor(hand_chips*mult)
{
    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_BARON);
    enter("S_2 H_K");
    TEST_ASSERT_EQ_DBL(play(1), 10, 0);
    h[0] = h[3];
    TEST_ASSERT_EQ_DBL(play(1), 15, 0);
    TEST_ASSERT_EQ_DBL(g->score, 25, 0);
}

static int cards_down(void)
{
    int down = 0;
    for (int i = 0; i < g->hand.card_count; i++) down += g->hand.cards[i]->face_down;
    return down;
}

static void t_disable_turns_cards(void)     // T-S1-056, blind.lua:355
{
    static const struct { int blind, before, after; } cases[] = { { GAME_BLIND_WALL, 2, 2 }, { GAME_BLIND_HOUSE, 8, 0 } };
    for (int i = 0; i < 2; i++)
    {
        begin_challenge("c_xray_1", cases[i].blind);
        own(JOKER_TYPE_LUCHADOR);
        enter(NULL);
        TEST_ASSERT_EQ_INT(cards_down(), cases[i].before);
        sell(0);
        TEST_ASSERT_EQ_INT(cards_down(), cases[i].after);
    }
}

static void t_chicots(void)     // T-S1-057, card.lua:2499 every Chicot calls Blind:disable
{
    static const int blinds[5] = { GAME_BLIND_WALL, GAME_BLIND_VIOLET_VESSEL, GAME_BLIND_WATER, GAME_BLIND_NEEDLE, GAME_BLIND_MANACLE };
    static const double targets[5][3] = { { 600, 300, 150 }, { 600, 200, 200.0 / 3 }, { 600, 600, 600 }, { 300, 300, 300 }, { 600, 600, 600 } };
    for (int b = 0; b < 5; b++)
        for (int n = 1; n <= 3; n++)
        {
            begin(blinds[b]);
            for (int i = 0; i < n; i++) own(JOKER_TYPE_CHICOT);
            enter_keep_target(NULL);
            TEST_ASSERT_EQ_DBL(game_get_current_blind_score(), targets[b][n - 1], 1e-9);
            ROUND(blinds[b] == GAME_BLIND_NEEDLE ? 1 + 3 * n : 4, blinds[b] == GAME_BLIND_WATER ? 4 * n : 4,
                  blinds[b] == GAME_BLIND_MANACLE ? 6 + 2 * n : 8);
            TEST_ASSERT_EQ_INT(game_util_get_hand_size(), blinds[b] == GAME_BLIND_MANACLE ? 7 + n : 8);
        }

    begin(GAME_BLIND_WALL);     // one obtained later only acts while the boss is not disabled, card.lua:571
    enter_keep_target(NULL);
    own_all(2, JOKER_TYPE_CHICOT, JOKER_TYPE_CHICOT);
    TEST_ASSERT_EQ_DBL(game_get_current_blind_score(), 600, 1e-9);
}

static void t_mr_bones(void)    // T-S1-036 state_events.lua:1146 no reward; T-S1-037 card.lua:3047 it leaves after its rent
{
    for (int rental = 0; rental < 2; rental++)
    {
        begin(GAME_BLIND_SMALL);
        own(JOKER_TYPE_MR_BONES)->rental = rental;
        enter_keep_target("S_7");
        g->wealth = rental ? 10 : 0;
        g->score = 100;
        g->current_hands = 1;
        play(1);
        TEST_ASSERT_EQ_INT(g->sub_stage, GAME_SUBSTAGE_INGAME_WON);
        TEST_ASSERT_EQ_INT(g->jokers.joker_count, 0);
        TEST_ASSERT_EQ_INT(g->wealth, rental ? 7 : 0);
        TEST_ASSERT_EQ_INT(g->cash_out_blind, 0);
        TEST_ASSERT_EQ_INT(g->cash_out_value, rental ? 1 : 0);  // the interest of $7
    }

    begin(GAME_BLIND_SMALL);        // only one is used up, and only when it was needed
    own_all(3, JOKER_TYPE_MR_BONES, JOKER_TYPE_JOKER, JOKER_TYPE_MR_BONES);
    enter_keep_target("S_7");
    g->score = 100;
    g->current_hands = 1;
    play(1);
    TEST_ASSERT(row_is(2, JOKER_TYPE_JOKER, JOKER_TYPE_MR_BONES));

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_MR_BONES);
    enter_keep_target("S_7");
    g->score = 1000;
    play(1);
    TEST_ASSERT_EQ_INT(g->cash_out_blind, 3);
    TEST_ASSERT_EQ_INT(g->jokers.joker_count, 1);
}

static void t_perkeo_keeps_value(void)      // T-S1-038, common_events.lua:2163 copy_card
{
    begin(GAME_BLIND_SMALL);
    struct ConsumableItem *fool = &g->consumables.items[g->consumables.item_count++];
    fool->type = ITEM_TYPE_TAROT;
    fool->tarot.type = TAROT_TYPE_FOOL;
    fool->tarot.sell_bonus = 7;
    TEST_ASSERT(joker_perkeo_duplicate_consumable(&g->consumables));
    TEST_ASSERT_EQ_INT(game_util_get_tarot_sell_price(&g->consumables.items[0].tarot), 8);
    TEST_ASSERT_EQ_INT(g->consumables.items[1].tarot.sell_bonus, 7);    // sells for $11 with T-S1-076
}

static void t_typecast_boss(void)   // T-S1-039 card.lua:506; T-S1-040 state_events.lua:246 the limit with its Negatives is 0
{
    begin_challenge("c_typecast_1", GAME_BLIND_WALL);
    g->ante = 4;
    own_all(2, JOKER_TYPE_ICE_CREAM, JOKER_TYPE_JOKER);
    J(1)->perishable = true;
    J(1)->perish_tally = 5;
    own_joker(JOKER_TYPE_EGG, CARD_EDITION_NEGATIVE);
    own(JOKER_TYPE_JOKER);
    enter_keep_target("S_7");
    g->score = 1e9;
    play(1);
    TEST_ASSERT(row_is(4, JOKER_TYPE_ICE_CREAM, JOKER_TYPE_JOKER, JOKER_TYPE_EGG, JOKER_TYPE_JOKER));
    TEST_ASSERT(!J(0)->eternal && !J(1)->eternal && J(2)->eternal && J(3)->eternal);
    TEST_ASSERT(!game_util_is_joker_slot_available());
    TEST_ASSERT_EQ_INT(g->joker_slots + g->jokers.negative_count, 0);
    game_remove_joker(0);
    game_remove_joker(0);
    game_remove_joker(1);
    TEST_ASSERT(!game_util_is_joker_slot_available());      // no room under the one Negative left either
    TEST_ASSERT(!spectral_can_use(g, SPECTRAL_TYPE_ANKH, false));
    own_joker(JOKER_TYPE_EGG, CARD_EDITION_NEGATIVE);
    TEST_ASSERT_EQ_INT(g->joker_slots + g->jokers.negative_count, 1);

    static uint8_t buffer[64 * 1024];
    size_t size = save_serialized_size(g);
    static struct GameState loaded;
    TEST_ASSERT(size <= sizeof(buffer) && save_serialize(g, buffer, size) && save_deserialize(&loaded, buffer, size));
    TEST_ASSERT_EQ_INT(loaded.joker_slots, -1);
}

static void t_generated_eternal(void)       // T-S1-041, common_events.lua:2133
{
    begin_challenge("c_non_perishable_1", GAME_BLIND_SMALL);
    own(JOKER_TYPE_RIFF_RAFF);
    enter(NULL);
    TEST_ASSERT(row_is(3, JOKER_TYPE_RIFF_RAFF, JOKER_TYPE_ABSTRACT_JOKER, JOKER_TYPE_SUPERPOSITION));
    TEST_ASSERT(J(1)->eternal && J(2)->eternal);
    tarot(TAROT_TYPE_JUDGEMENT, 0);
    TEST_ASSERT(J(3)->eternal);
    spectral(SPECTRAL_TYPE_SOUL);
    TEST_ASSERT_EQ_INT(J(4)->type, JOKER_TYPE_CHICOT);
    TEST_ASSERT(J(4)->eternal);

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_RIFF_RAFF);
    enter(NULL);
    TEST_ASSERT(!J(1)->eternal && !J(2)->eternal);
}

static void t_all_stone_targets(void)       // T-S1-044, common_events.lua:2271-2300: rank falls back to the Ace, id does not
{
    begin(GAME_BLIND_SMALL);
    for (int i = 0; i < g->full_deck.card_count; i++) g->full_deck.cards[i]->enhancement = CARD_ENHANCEMENT_STONE;
    g_seedrun.round_open = true;
    seedrun_end_round(g);
    TEST_ASSERT_EQ_INT(g_seedrun.idol_front, -1);
    own_all(2, JOKER_TYPE_THE_IDOL, JOKER_TYPE_MAIL_IN_REBATE);
    TEST_ASSERT_EQ_INT(J(0)->param1, CARD_RANK_ACE * 4 + CARD_SUIT_SPADES);
    TEST_ASSERT_EQ_INT(J(1)->param1, CARD_RANK_ACE);
    enter("S_8 S_A S_T C_8");
    TEST_ASSERT_EQ_DBL(play(1), 26, 0);
    h[0] = h[1];
    TEST_ASSERT_EQ_DBL(play(1), 16, 0);
    h[0] = h[3];
    TEST_ASSERT_EQ_DBL(play(1), 13, 0);
    int dollars = g->wealth;
    h[0] = h[2];
    discard(1);
    TEST_ASSERT_EQ_INT(g->wealth, dollars + 5);
}

static void t_exact_x_mult(void)    // T-S1-049: the game adds 0.1, 0.2 and 0.01 up in doubles, then floors the score
{
    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_VAMPIRE);
    enter("S_T+mult H_T+mult");
    for (int i = 0; i < 3; i++)
    {
        struct Card a = { .enhancement = CARD_ENHANCEMENT_BONUS }, b = a, *cards[2] = { &a, &b };
        TEST_ASSERT(joker_on_hand_before(J(0), cards, 2, false, g->stats.poker_hands_played, GAME_POKER_HAND_PAIR));
    }
    TEST_ASSERT_EQ_DBL(play(2), 107, 0);        // 30 x 2 x 1.7999999999999998
    TEST_ASSERT_EQ_INT(J(0)->param1, 180);

    static uint8_t buffer[64 * 1024];
    static struct GameState loaded;
    double exact = joker_x_mult(J(0));
    TEST_ASSERT(exact < 1.8);
    size_t size = save_serialized_size(g);
    TEST_ASSERT(save_serialize(g, buffer, size) && save_deserialize(&loaded, buffer, size));
    TEST_ASSERT(joker_x_mult(&loaded.jokers.jokers[0]) == exact);

    begin(GAME_BLIND_SMALL);        // a copy uses the same number
    own_all(2, JOKER_TYPE_BLUEPRINT, JOKER_TYPE_VAMPIRE);
    enter("S_9");
    J(1)->x_mult = exact;
    J(1)->param1 = 180;
    TEST_ASSERT_EQ_DBL(play(1), floor(14 * (exact * exact)), 0);

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_STEEL_JOKER);
    enter("S_7");
    for (int i = 0; i < 7; i++) g->current_deck.cards[i]->enhancement = CARD_ENHANCEMENT_STEEL;
    TEST_ASSERT_EQ_DBL(play(1), 28, 0);         // 1 + 0.2 * 7 is above 2.4

    struct Joker ramen = { .type = JOKER_TYPE_RAMEN, .param1 = 200 };
    for (int i = 0; i < 12; i++) TEST_ASSERT(!joker_ramen_on_discard(&ramen, 5));
    TEST_ASSERT(joker_x_mult(&ramen) == 1.3999999999999995);
    TEST_ASSERT_EQ_INT(ramen.param1, 140);

    struct Joker constellation = { .type = JOKER_TYPE_CONSTELLATION, .param1 = 100 };
    for (int i = 0; i < 8; i++) joker_on_planet_used(&constellation);
    TEST_ASSERT(joker_x_mult(&constellation) == 1.8000000000000007);
}

// The held cards as the script prints them: "S_9", with a star for a Stone Card
static bool hand_is(const char *expected)
{
    char shown[80] = "";
    for (int i = 0; i < g->hand.card_count; i++)
    {
        const struct Card *c = g->hand.cards[i];
        size_t n = strlen(shown);
        snprintf(shown + n, sizeof(shown) - n, "%s%c_%c%s", i ? " " : "", "HCDS"[c->suit], "23456789TJQKA"[c->rank],
                 c->enhancement == CARD_ENHANCEMENT_STONE ? "*" : "");
    }
    if (strcmp(shown, expected) == 0) return true;
    printf("  hand: %s\n", shown);
    return false;
}

static void t_sort_order(void)      // T-S1-050, card.lua:950 get_nominal
{
    begin(GAME_BLIND_SMALL);
    enter("H_9+mult D_9+glass S_K S_9 C_9 H_2+stone D_2+stone S_K+stone");
    TEST_ASSERT(hand_is("S_K S_9 H_9 C_9 D_9 D_2* H_2* S_K*"));
    TEST_ASSERT_EQ_DBL(play(2), 336, 0);

    begin(GAME_BLIND_SMALL);
    enter("S_K+stone H_K+stone C_2+stone D_A+stone S_2+stone H_2 D_2 S_K");
    TEST_ASSERT(hand_is("S_K H_2 D_2 D_A* C_2* H_K* S_K* S_2*"));
    g->sort_criteria = SORT_CRITERIA_SUIT;
    game_sort_hand();
    TEST_ASSERT(hand_is("S_K H_2 D_2 D_A* C_2* H_K* S_K* S_2*"));
    modify(h[7], "D_K");
    game_sort_hand();
    TEST_ASSERT(hand_is("H_2 D_K D_2 D_A* C_2* H_K* S_K* S_2*"));
}

static void t_dna_copy_last(void)   // T-S1-051, card.lua:3508 the copy is not sorted in
{
    begin(GAME_BLIND_SMALL);
    own_all(2, JOKER_TYPE_DNA, JOKER_TYPE_RAISED_FIST);
    enter("S_Q H_K+steel C_2 D_2 S_2 H_2 S_3 H_3");
    g->current_deck.card_count = 0;     // no draw, which would sort
    TEST_ASSERT_EQ_DBL(play(1), 82, 0);
    TEST_ASSERT(hand_is("H_K S_3 H_3 S_2 H_2 C_2 D_2 S_Q"));

    begin(GAME_BLIND_SMALL);        // a Queen the player moved before the Steel King stays there
    own_all(2, JOKER_TYPE_DNA, JOKER_TYPE_SHOOT_THE_MOON);
    enter("S_A H_Q H_K+steel");
    TEST_ASSERT(g->hand.cards[1] == h[2] && g->hand.cards[2] == h[1]);
    g->hand.cards[1] = h[1];
    g->hand.cards[2] = h[2];
    TEST_ASSERT_EQ_DBL(play(1), 336, 0);
}

static void t_refused_hand_debuffs(void)    // T-S1-052, state_events.lua:1080 runs for a hand the boss refused too
{
    begin_challenge("c_double_nothing_1", GAME_BLIND_PSYCHIC);
    enter("S_7 H_7");
    TEST_ASSERT_EQ_DBL(play(2), 0, 0);
    TEST_ASSERT(h[0]->perma_debuff && h[1]->perma_debuff);
}

static void t_matador_bosses(void)      // T-S1-053, blind.lua:520 debuff_hand clears what press_play set
{
    static const int paid[] = { GAME_BLIND_CLUB, GAME_BLIND_VERDANT_LEAF, GAME_BLIND_FLINT, GAME_BLIND_GOAD, GAME_BLIND_HEAD, GAME_BLIND_PLANT, GAME_BLIND_WINDOW };
    for (int b = GAME_BLIND_LARGE + 1; b < GAME_BLIND_TYPE_COUNT; b++)
    {
        int expected = b == GAME_BLIND_TOOTH ? 95 : 100;
        for (int i = 0; i < 7; i++) if (paid[i] == b) expected = 108;
        begin(b);
        own(JOKER_TYPE_MATADOR);
        enter("S_7 H_7 C_K D_K S_9 H_2 C_3 D_4");
        g->wealth = 100;
        if (b == GAME_BLIND_CERULEAN_BELL)      // the forced card is one of the five
        {
            int forced = 0;
            while (!h[forced]->forced_selection) forced++;
            struct Card *c = h[forced];
            h[forced] = h[0];
            h[0] = c;
        }
        play(5);
        if (g->wealth != expected) printf("  %s\n", g_blind_types[b].name);
        TEST_ASSERT_EQ_INT(g->wealth, expected);
    }
}

// The first `count` cards named become the whole hand
static void hold(int count)
{
    g->hand.card_count = count;
    for (int i = 0; i < count; i++) g->hand.cards[i] = h[i];
}

static void t_hook_discards(void)       // T-S1-054, state_events.lua:387 with hook = true
{
    begin(GAME_BLIND_HOOK);
    own(JOKER_TYPE_GREEN_JOKER)->param1 = 5;
    enter("S_7");
    play(1);
    TEST_ASSERT_EQ_INT(J(0)->param1, 5);        // -1 for the discard, +1 for the hand
    TEST_ASSERT_EQ_INT(g->stats.cards_discarded, 2);
    TEST_ASSERT_EQ_INT(g->current_discards, 4);

    begin(GAME_BLIND_HOOK);
    own(JOKER_TYPE_RAMEN);
    enter("S_7");
    play(1);
    TEST_ASSERT_EQ_DBL(joker_x_mult(J(0)), 1.98, 1e-12);

    for (int held = 1; held <= 2; held++)
    {
        begin(GAME_BLIND_HOOK);
        own_all(2, JOKER_TYPE_TRADING_CARD, JOKER_TYPE_BURNT_JOKER);
        enter("S_7+Purple S_9+Purple S_T+Purple");
        hold(held + 1);
        g->wealth = 0;
        play(1);
        TEST_ASSERT_EQ_INT(g->wealth, held == 1 ? 3 : 0);
        TEST_ASSERT_EQ_INT(g->full_deck.card_count, held == 1 ? 51 : 52);
        TEST_ASSERT_EQ_INT(g->consumables.item_count, held);
        TEST_ASSERT_EQ_INT(g->poker_hand_level[GAME_POKER_HAND_HIGH_CARD], 1);
    }

    begin(GAME_BLIND_HOOK);         // handed over left to right, whichever card is drawn first
    enter("");
    for (int i = 0; i < 20; i++)
    {
        struct Card *out[2];
        hold(8);
        TEST_ASSERT_EQ_INT(blind_on_press_play(g, out), 2);
        int at[2] = { 0, 0 };
        for (int k = 0; k < 2; k++) while (h[at[k]] != out[k]) at[k]++;
        TEST_ASSERT(at[0] < at[1]);
    }
}

static void t_ox_target(void)       // T-S1-055, state_events.lua:129 only a beaten boss moves the target
{
    begin(GAME_BLIND_WALL);
    TEST_ASSERT_EQ_INT(g->blind_state.ox_most_played_hand, GAME_POKER_HAND_HIGH_CARD);
    for (int blind = GAME_BLIND_SMALL; blind <= GAME_BLIND_WALL; blind += GAME_BLIND_WALL - GAME_BLIND_SMALL)
    {
        begin(blind);
        enter_keep_target("S_7 H_7");
        g->score = 1e9;
        play(2);
        TEST_ASSERT_EQ_INT(g->blind_state.ox_most_played_hand, blind == GAME_BLIND_WALL ? GAME_POKER_HAND_PAIR : GAME_POKER_HAND_HIGH_CARD);
    }

    // hands tied: the last one of pairs(G.GAME.hands)
    static const int order[] = { GAME_POKER_HAND_FLUSH_HOUSE, GAME_POKER_HAND_FULL_HOUSE, GAME_POKER_HAND_FLUSH, GAME_POKER_HAND_PAIR,
        GAME_POKER_HAND_HIGH_CARD, GAME_POKER_HAND_STRAIGHT_FLUSH, GAME_POKER_HAND_STRAIGHT, GAME_POKER_HAND_TWO_PAIR,
        GAME_POKER_HAND_FLUSH_FIVE, GAME_POKER_HAND_FIVE_OF_A_KIND, GAME_POKER_HAND_THREE_OF_A_KIND, GAME_POKER_HAND_FOUR_OF_A_KIND };
    begin(GAME_BLIND_WALL);
    for (int i = 0; i < 12; i++)
        for (int j = i + 1; j < 12; j++)
        {
            memset(g->stats.poker_hands_played, 0, sizeof(g->stats.poker_hands_played));
            g->stats.poker_hands_played[order[i]] = g->stats.poker_hands_played[order[j]] = 9;
            g_seedrun.round_open = true;
            seedrun_end_round(g);
            TEST_ASSERT_EQ_INT(g->blind_state.ox_most_played_hand, order[j]);
        }
}

static void t_late_chicot_wins(void)    // T-S1-058, blind.lua:399
{
    static const int blinds[2] = { GAME_BLIND_WALL, GAME_BLIND_HOOK };
    for (int i = 0; i < 2; i++)
    {
        begin_seed("ABCD1234", blinds[i]);
        enter_keep_target("S_7");
        g->score = 700;     // of 1200 and of 600
        spectral(SPECTRAL_TYPE_SOUL);
        TEST_ASSERT(row_is(1, JOKER_TYPE_CHICOT));
        TEST_ASSERT_EQ_INT(g->sub_stage, GAME_SUBSTAGE_INGAME_WON);
        TEST_ASSERT_EQ_INT(g->cash_out_blind, 5);
    }

    begin(GAME_BLIND_WALL);         // not enough yet: the round goes on
    enter_keep_target("S_7");
    g->score = 500;
    spectral(SPECTRAL_TYPE_SOUL);
    TEST_ASSERT_EQ_INT(g->sub_stage, GAME_SUBSTAGE_INGAME_PICK_HAND);
}

static void t_bell_card_stays(void)     // T-S1-059, cardarea.lua:201
{
    begin(GAME_BLIND_CERULEAN_BELL);
    enter("");
    int forced = 0;
    while (!h[forced]->forced_selection) forced++;
    struct Card *card = h[forced], *other = h[forced == 0];
    h[0] = card;
    h[1] = other;
    tarot(TAROT_TYPE_MAGICIAN, 2);
    TEST_ASSERT(card->enhancement == CARD_ENHANCEMENT_LUCKY && other->enhancement == CARD_ENHANCEMENT_LUCKY);
    TEST_ASSERT(card->selected && !other->selected);
    TEST_ASSERT_EQ_INT(g->selected_cards_count, 1);
    TEST_ASSERT_EQ_INT(g->current_poker_hand, GAME_POKER_HAND_HIGH_CARD);
    spectral(SPECTRAL_TYPE_TALISMAN);
    TEST_ASSERT(card->seal == CARD_SEAL_GOLD && card->selected);
}

static void t_fool(void)        // T-S1-060, card.lua:1551
{
    begin(GAME_BLIND_SMALL);
    enter("");
    TEST_ASSERT(!game_util_can_tarot_be_used(TAROT_TYPE_FOOL, true));
    tarot(TAROT_TYPE_HERMIT, 0);
    TEST_ASSERT(game_util_can_tarot_be_used(TAROT_TYPE_FOOL, true));
    tarot(TAROT_TYPE_FOOL, 0);
    TEST_ASSERT_EQ_INT(g->consumables.item_count, 1);
    TEST_ASSERT_EQ_INT(g->consumables.items[0].tarot.type, TAROT_TYPE_HERMIT);
    TEST_ASSERT_EQ_INT(g->last_used_consumable_tarot_planet_type, TAROT_TYPE_FOOL);
    TEST_ASSERT(!game_util_can_tarot_be_used(TAROT_TYPE_FOOL, true));

    g->last_used_consumable_item_type = ITEM_TYPE_PLANET;       // the Planet with the number of The Fool
    g->last_used_consumable_tarot_planet_type = TAROT_TYPE_FOOL;
    tarot(TAROT_TYPE_FOOL, 0);
    TEST_ASSERT_EQ_INT(g->consumables.items[1].type, ITEM_TYPE_PLANET);
}

static void t_room_before_use(void)     // T-S1-061, card.lua:1547; T-S1-062, card.lua:1533
{
    static const int creators[3] = { TAROT_TYPE_FOOL, TAROT_TYPE_EMPEROR, TAROT_TYPE_PRIESTESS };
    begin(GAME_BLIND_SMALL);
    g->last_used_consumable_item_type = ITEM_TYPE_TAROT;
    g->last_used_consumable_tarot_planet_type = TAROT_TYPE_HERMIT;
    for (int full = 0; full < 2; full++)
    {
        for (int i = 0; i < 3; i++)
        {
            TEST_ASSERT(game_util_can_tarot_be_used(creators[i], true));
            TEST_ASSERT(game_util_can_tarot_be_used(creators[i], false) == !full);
        }
        TEST_ASSERT(game_util_can_tarot_be_used(TAROT_TYPE_HERMIT, false));
        g->consumables.item_count = 2;
        for (int i = 0; i < 2; i++) g->consumables.items[i].type = ITEM_TYPE_TAROT;
    }

    TEST_ASSERT(!game_util_can_tarot_be_used(TAROT_TYPE_WHEEL_FORTUNE, true));
    own_joker(JOKER_TYPE_JOKER, CARD_EDITION_FOIL);
    TEST_ASSERT(!game_util_can_tarot_be_used(TAROT_TYPE_WHEEL_FORTUNE, true));
    own(JOKER_TYPE_EGG);
    TEST_ASSERT(game_util_can_tarot_be_used(TAROT_TYPE_WHEEL_FORTUNE, true));
}

static void t_copies_face_up(void)      // T-S1-063, common_events.lua:2163 copy_card
{
    begin(GAME_BLIND_SMALL);
    enter("S_7");
    h[0]->face_down = true;
    pick(1);
    use(ITEM_TYPE_SPECTRAL, SPECTRAL_TYPE_CRYPTID, 1);
    TEST_ASSERT_EQ_INT(g->hand.card_count, 10);
    TEST_ASSERT_EQ_INT(cards_down(), 1);

    begin(GAME_BLIND_SMALL);
    enter("");
    h[0] = g->hand.cards[0];
    h[1] = g->hand.cards[7];
    h[1]->face_down = true;
    tarot(TAROT_TYPE_DEATH, 2);
    TEST_ASSERT(h[0]->rank == h[1]->rank && h[0]->suit == h[1]->suit);
    TEST_ASSERT(!h[0]->face_down && h[1]->face_down);
}

static void t_hiker_32_bits(void)       // T-S1-064
{
    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_HIKER);
    enter("S_7");
    h[0]->extra_chips = 65535;
    TEST_ASSERT_EQ_DBL(play(1), 5 + 7 + 65535, 0);
    TEST_ASSERT_EQ_INT(h[0]->extra_chips, 65540);
}

static void t_reused_card_slots(void)   // T-S1-065
{
    begin(GAME_BLIND_SMALL);
    enter("");
    for (int i = 0; i < 2000; i++)
    {
        struct Card *card = game_set_new_card();
        TEST_ASSERT(card != NULL);
        if (card == NULL) return;
        card->suit = CARD_SUIT_SPADES;
        card->rank = CARD_RANK_ACE;
        game_add_card_to_full_deck(card);
        TEST_ASSERT_EQ_INT(g->full_deck.card_count, 53);
        if (i < 1999) game_remove_card_from_full_deck(card);
    }
    TEST_ASSERT_EQ_INT(g->all_cards.card_count, MAX_CARDS);

    // the deck is still the 52 cards and the new one, each once
    seedrun_deal(g, &g->current_deck);
    TEST_ASSERT_EQ_INT(g->current_deck.card_count, 53);
    for (int i = 0; i < 53; i++)
        for (int j = 0; j < i; j++)
            TEST_ASSERT(g->current_deck.cards[i] != g->current_deck.cards[j] && g->full_deck.cards[i] != g->full_deck.cards[j]);
    TEST_ASSERT(g->current_deck.cards[0] == g->full_deck.cards[52]);    // a new card goes to the bottom

    static uint8_t buffer[80 * 1024];
    static struct GameState loaded;
    size_t size = save_serialized_size(g);
    TEST_ASSERT(size <= sizeof(buffer) && save_serialize(g, buffer, size) && save_deserialize(&loaded, buffer, size));
    TEST_ASSERT_EQ_INT(loaded.full_deck.card_count, 53);

    // every way of making a card finds a slot, and a Spectral still names the card it destroyed
    own(JOKER_TYPE_CANIO);
    enter("H_K H_K H_K H_K H_K H_K H_K H_K");
    TEST_ASSERT(joker_certificate_create_card(g));
    int cards = g->full_deck.card_count;
    for (int i = 0; i < g->hand.card_count; i++) modify(g->hand.cards[i], "H_K");
    spectral(SPECTRAL_TYPE_INCANTATION);
    TEST_ASSERT_EQ_INT(g->full_deck.card_count, cards - 1 + 4);
    TEST_ASSERT_EQ_INT(J(0)->param1, 200);

    // twins sort by age, not by slot
    struct Card *old = &g->all_cards.cards[900], *young = &g->all_cards.cards[3];
    *old = *young = *g->full_deck.cards[0];
    g_seedrun.card_sort_id[900] = 60;
    g_seedrun.card_sort_id[3] = 0;
    TEST_ASSERT(seedrun_shown_before(g, old, young) && !seedrun_shown_before(g, young, old));
}

static void t_ante_39(void)     // T-S1-066, misc_functions.lua:919 get_blind_amount
{
    static const double ante_38[3] = { 4.5e288, 9e288, 1.8e289 };
    for (int scaling = 0; scaling < 3; scaling++)
    {
        TEST_ASSERT_EQ_DBL(stake_ante_base_score(scaling, 38) / ante_38[scaling], 1, 1e-12);
        for (int ante = 39; ante < 45; ante++)
        {
            double amount = stake_ante_base_score(scaling, ante);
            TEST_ASSERT(amount != amount);
        }
    }
    TEST_ASSERT(!joker_mr_bones_saves(1e308, stake_ante_base_score(0, 39)));

    begin(GAME_BLIND_SMALL);
    own(JOKER_TYPE_MR_BONES);
    g->ante = 39;
    g->endless = true;
    enter_keep_target("S_7");
    g->score = 1e308;
    play(1);
    TEST_ASSERT_EQ_INT(g->sub_stage, GAME_SUBSTAGE_INGAME_PICK_HAND);   // no hand is enough
    TEST_ASSERT_EQ_INT(g->hand.card_count, 8);
    own(JOKER_TYPE_EGG);
    sell(1);
    TEST_ASSERT_EQ_INT(g->sub_stage, GAME_SUBSTAGE_INGAME_PICK_HAND);
    g->current_hands = 1;
    h[0] = g->hand.cards[0];
    play(1);
    TEST_ASSERT_EQ_INT(g->sub_stage, GAME_SUBSTAGE_INGAME_LOST_END);    // Mr. Bones does not save it either
    char text[32];
    format_score(game_get_current_blind_score(), text, sizeof(text));
    TEST_ASSERT(strcmp(text, "nan") == 0);
}

int test_s1a(void)
{
    g_test_failures = 0;
    t_debuffed_face();
    t_debuffed_wild_blackboard();
    t_changed_cards_recheck();
    t_new_ability_clears_flags();
    t_vampire_once_per_card();
    t_hand_judged_once();
    t_tallies_before_vampire();
    t_stencil();
    t_copied_swashbuckler();
    t_red_card();
    t_erosion_challenge();
    t_certificate_hologram();
    t_glass_joker();
    t_burglar();
    t_round_start_continue();
    t_sliced_jokers_stay();
    t_riff_raff_room();
    t_showman_riff_raff();
    t_sold_copies();
    t_discard_jokers();
    t_hand_size_draws();
    t_luxury_tax();
    t_acorn_pinned();
    t_hex_on_pareidolia();
    // group 4
    t_debuffed_wild_flush();
    t_score_floored();
    t_disable_turns_cards();
    t_chicots();
    t_mr_bones();
    t_perkeo_keeps_value();
    t_typecast_boss();
    t_generated_eternal();
    t_all_stone_targets();
    t_exact_x_mult();
    t_sort_order();
    t_dna_copy_last();
    t_refused_hand_debuffs();
    t_matador_bosses();
    t_hook_discards();
    t_ox_target();
    t_late_chicot_wins();
    t_bell_card_stays();
    t_fool();
    t_room_before_use();
    t_copies_face_up();
    t_hiker_32_bits();
    t_reused_card_slots();
    t_ante_39();
    // NEXT
    return g_test_failures;
}
