// tests/test_unlocks.c -- what a profile unlocks and discovers, and what that does to the pools (T-S1-090 to 097).
// Expected values come from the 1.0.1o Lua: start_run with a new profile through tools/oracle, unlock_condition of game.lua.

#include "global.h"
#include "core/blinds.h"
#include "tests.h"

extern int g_automated_event_stack_pos;

static struct GameState *const g = &g_game_state;
static struct Profile *P;       // the game's own

static void settle(void)
{
    int i = 0;
    while (g_automated_event_stack_pos >= 0 && i++ < 400000)
    {
        automated_event_run();
        event_run();
    }
    TEST_ASSERT(i < 400000);
}

static void frame(void) { game_update(); }

// A new profile whose tutorial is over, in a fresh unseeded run
static void fresh_run(void)
{
    profile_init(P);
    P->tutorial = PROFILE_TUTORIAL_DONE;
    unlocks_set_profile(P);
    game_new_random_run(DECK_RED, STAKE_WHITE, 12345);
}

static int locked(int set)
{
    int n = 0;
    for (int i = 0; i < BC_COUNT; i++) n += bala_centers[i].set == set && !profile_is_unlocked(P, i);
    return n;
}

static void t_new_profile(void)
{
    TEST_CASE();
    profile_init(P);
    TEST_ASSERT_EQ_INT(locked(BSET_JOKER), 45);
    TEST_ASSERT_EQ_INT(locked(BSET_VOUCHER), 16);
    TEST_ASSERT_EQ_INT(locked(BSET_BACK), 14);
    TEST_ASSERT_EQ_INT(locked(BSET_TAROT) + locked(BSET_PLANET) + locked(BSET_SPECTRAL) + locked(BSET_BOOSTER), 0);
    for (int i = 0; i < BC_COUNT; i++) TEST_ASSERT_EQ_INT(profile_is_discovered(P, i), i == BC_B_RED || i == BC_J_JOKER);
    TEST_ASSERT(P->tags_discovered == 0 && P->blinds_discovered == 0 && P->challenges_open == 0 && !P->all_unlocked);
}

static char s_text[400];
static void add(const char *key)
{
    if (s_text[0] != '\0') strcat(s_text, " ");
    strcat(s_text, key);
}

static void add_singles(void)
{
    for (int i = 0; i < g->shop.total_items; i++) add(bala_centers[seedrun_item_card(&g->shop.items[i]).center].key);
}

static const char *shop_text(void)
{
    s_text[0] = '\0';
    add_singles();
    for (int i = 0; i < g->shop.total_vouchers; i++)
        if (g->shop.vouchers[i].available) add(bala_centers[seedrun_voucher_center(g->shop.vouchers[i].type)].key);
    for (int i = 0; i < g->shop.total_boosters; i++)
    {
        const struct BoosterPack *pack = &g->shop.boosters[i].booster;
        add(bala_centers[seedrun_pack_center(pack->type, pack->size, pack->image)].key);
    }
    return s_text;
}

static const char *start_text(void)
{
    s_text[0] = '\0';
    add(bala_bosses[seedrun_boss_id(g->current_blinds[2].type)].key);
    add(bala_centers[seedrun_voucher_center(g->current_ante_voucher)].key);
    for (int i = 0; i < 2; i++) add(bala_tags[seedrun_tag_id(g->blind_tags[i].type)].key);
    return s_text;
}

// Beats the blind the way the scoring event ends a round, up to the shop
static void win_blind(void)
{
    game_increment_played_poker_hand(GAME_POKER_HAND_HIGH_CARD);
    if (g->blind > GAME_BLIND_LARGE) deck_on_boss_defeat(g);
    tag_on_round_end(g);
    blind_on_defeat(g);
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_WON);
    game_go_to_stage(GAME_STAGE_SHOP, GAME_SUBSTAGE_SHOP_MAIN);
}

// The same six shops and one reroll in each, from the game with a new profile
static const struct { const char *seed, *start, *shops[6][2]; } FRESH[] =
{
    { "ABCD1234", "bl_hook v_paint_brush tag_charm tag_double",
      { { "c_judgement c_earth v_paint_brush p_buffoon_normal_1 p_arcana_normal_1", "j_sixth_sense j_ride_the_bus" },
        { "j_popcorn c_venus v_paint_brush p_arcana_normal_2 p_buffoon_normal_1", "j_ceremonial c_mars" },
        { "j_smiley j_splash v_seed_money p_celestial_jumbo_2 p_arcana_normal_4", "j_odd_todd j_splash" },
        { "j_greedy_joker c_strength v_seed_money p_standard_normal_4 p_celestial_normal_3", "j_sly j_ice_cream" },
        { "j_splash j_sly v_seed_money p_spectral_normal_2 p_arcana_normal_3", "c_lovers j_crafty" },
        { "j_crafty j_lusty_joker v_directors_cut p_celestial_jumbo_1 p_standard_normal_4", "j_8_ball j_card_sharp" } } },
    { "7LB2WVPK", "bl_club v_grabber tag_juggle tag_coupon",
      { { "c_venus j_walkie_talkie v_grabber p_buffoon_normal_1 p_standard_normal_3", "j_splash c_mars" },
        { "c_heirophant j_blue_joker v_grabber p_celestial_normal_4 p_arcana_normal_2", "j_gros_michel j_crazy" },
        { "c_fool j_8_ball v_wasteful p_arcana_normal_3 p_standard_normal_4", "j_diet_cola c_devil" },
        { "c_chariot j_joker v_wasteful p_standard_jumbo_1 p_standard_normal_4", "j_blue_joker j_chaos" },
        { "j_gluttenous_joker j_droll v_wasteful p_standard_normal_3 p_arcana_jumbo_1", "j_runner j_hallucination" },
        { "j_egg c_tower v_seed_money p_celestial_normal_2 p_arcana_jumbo_2", "c_venus j_trousers" } } },
    { "G3ZJ5PDS", "bl_window v_reroll_surplus tag_d_six tag_juggle",
      { { "j_ice_cream j_luchador v_reroll_surplus p_buffoon_normal_1 p_standard_normal_3", "c_devil j_golden" },
        { "j_space j_hiker v_reroll_surplus p_celestial_normal_2 p_spectral_jumbo_1", "j_loyalty_card j_joker" },
        { "j_hiker c_uranus v_hone p_spectral_normal_2 p_standard_normal_3", "j_scholar c_uranus" },
        { "j_crazy j_banner v_hone p_arcana_normal_3 p_celestial_jumbo_2", "j_diet_cola j_madness" },
        { "j_even_steven c_sun v_hone p_celestial_jumbo_2 p_standard_normal_3", "j_riff_raff j_banner" },
        { "j_devious j_green_joker v_grabber p_standard_normal_3 p_buffoon_jumbo_1", "c_heirophant c_chariot" } } },
};

static void t_fresh_shops(void)
{
    for (int s = 0; s < 3; s++)
    {
        TEST_CASE();
        profile_init(P);
        struct Profile before = *P;
        unlocks_set_profile(P);
        game_new_run(DECK_RED, STAKE_WHITE, FRESH[s].seed);
        TEST_ASSERT_STR_EQ(start_text(), FRESH[s].start);
        for (int i = 0; i < 6; i++)
        {
            game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);
            settle();
            win_blind();
            TEST_ASSERT_STR_EQ(shop_text(), FRESH[s].shops[i][0]);
            g->wealth = 500;
            game_shop_reroll();
            s_text[0] = '\0';
            add_singles();
            TEST_ASSERT_STR_EQ(s_text, FRESH[s].shops[i][1]);
            game_go_to_stage(GAME_STAGE_BLINDS, GAME_SUBSTAGE_BLINDS_DEFAULT);
            settle();
            frame();
        }
        TEST_ASSERT_EQ_INT(memcmp(&before, P, sizeof(before)), 0);      // a typed seed unlocks and discovers nothing
    }
}

// ---------- every unlock condition ----------

static void only(int center)     // `center` is open now, and it was not before
{
    if (!profile_is_unlocked(P, center)) printf("  still locked: %s\n", bala_centers[center].key);
    TEST_ASSERT(profile_is_unlocked(P, center));
    fresh_run();
    TEST_ASSERT(!profile_is_unlocked(P, center));
}

static void t_career(void)
{
    static const struct { int center; enum ProfileCounter counter; int amount; } table[] =
    {
        { BC_J_MR_BONES, PROFILE_LOSSES, 5 }, { BC_J_ACROBAT, PROFILE_HANDS_PLAYED, 200 }, { BC_J_SOCK_AND_BUSKIN, PROFILE_FACES_PLAYED, 300 },
        { BC_J_SWASHBUCKLER, PROFILE_JOKERS_SOLD, 20 }, { BC_J_BURNT, PROFILE_CARDS_SOLD, 50 }, { BC_V_OVERSTOCK_PLUS, PROFILE_SHOP_DOLLARS, 2500 },
        { BC_V_REROLL_GLUT, PROFILE_REROLLS, 100 }, { BC_V_OMEN_GLOBE, PROFILE_TAROT_PACKS, 25 }, { BC_V_OBSERVATORY, PROFILE_PLANET_PACKS, 25 },
        { BC_V_NACHO_TONG, PROFILE_CARDS_PLAYED, 2500 }, { BC_V_RECYCLOMANCY, PROFILE_CARDS_DISCARDED, 2500 }, { BC_V_TAROT_TYCOON, PROFILE_TAROTS_BOUGHT, 50 },
        { BC_V_PLANET_TYCOON, PROFILE_PLANETS_BOUGHT, 50 }, { BC_V_ILLUSION, PROFILE_CARDS_BOUGHT, 20 },
    };
    fresh_run();
    for (int i = 0; i < (int)(sizeof(table) / sizeof(table[0])); i++)
    {
        TEST_CASE();
        P->counters[table[i].counter] = table[i].amount - 1;
        unlocks_check_career(P);
        TEST_ASSERT(!profile_is_unlocked(P, table[i].center));
        unlocks_count(g, table[i].counter, 1);
        frame();
        TEST_ASSERT(!profile_is_unlocked(P, table[i].center));      // game.lua:1692: only in the main menu
        unlocks_check_career(P);
        only(table[i].center);
    }
    P->blinds_discovered = 0xFFFFFF;                                // 24
    unlocks_check_career(P);
    TEST_ASSERT(!profile_is_unlocked(P, BC_V_RETCON));
    P->blinds_discovered |= 1u << 28;
    unlocks_check_career(P);
    only(BC_V_RETCON);
}

static struct Joker *joker(int type, int edition)
{
    struct Joker j;
    memset(&j, 0, sizeof(j));
    j.type = type;
    j.edition = edition;
    game_add_joker(&j);
    return &g->jokers.jokers[g->jokers.joker_count - 1];
}

static struct Card *deck_card(int i) { return g->full_deck.cards[i]; }

static void t_run_state(void)
{
    static const struct { int center, suit; } suits[] =
        { { BC_J_ROUGH_GEM, CARD_SUIT_DIAMONDS }, { BC_J_BLOODSTONE, CARD_SUIT_HEARTS }, { BC_J_ARROWHEAD, CARD_SUIT_SPADES }, { BC_J_ONYX_AGATE, CARD_SUIT_CLUBS } };
    fresh_run();
    for (int s = 0; s < 4; s++)
    {
        TEST_CASE();
        for (int i = 0; i < 52; i++) deck_card(i)->suit = i < 29 ? suits[s].suit : (suits[s].suit + 1) % 4;
        for (int i = 0; i < 6; i++) deck_card(51 - i)->suit = (suits[s].suit + 2) % 4;
        frame();
        for (int k = 0; k < 4; k++) TEST_ASSERT(!profile_is_unlocked(P, suits[k].center));
        deck_card(51)->suit = suits[s].suit;
        frame();
        only(suits[s].center);
    }

    TEST_CASE();
    static const struct { int center, enhancement, count; } kinds[] =
        { { BC_J_SMEARED, CARD_ENHANCEMENT_WILD, 3 }, { BC_J_GLASS, CARD_ENHANCEMENT_GLASS, 5 }, { BC_J_DRIVERS_LICENSE, CARD_ENHANCEMENT_BONUS, 16 } };
    for (int k = 0; k < 3; k++)
    {
        for (int i = 0; i < kinds[k].count; i++)
        {
            frame();
            TEST_ASSERT(!profile_is_unlocked(P, kinds[k].center));
            deck_card(i)->enhancement = kinds[k].enhancement;
        }
        frame();
        only(kinds[k].center);
    }
    deck_card(0)->enhancement = CARD_ENHANCEMENT_GOLD;
    deck_card(1)->seal = CARD_SEAL_GOLD;
    frame();
    TEST_ASSERT(!profile_is_unlocked(P, BC_J_CERTIFICATE));
    deck_card(0)->seal = CARD_SEAL_GOLD;
    frame();
    only(BC_J_CERTIFICATE);

    TEST_CASE();                                        // money, Vouchers of the run, hand size, ante
    g->wealth = 399;
    frame();
    TEST_ASSERT(!profile_is_unlocked(P, BC_J_SATELLITE));
    g->wealth = 400;
    frame();
    only(BC_J_SATELLITE);
    for (int i = 0; i < 9; i++) g->vouchers_owned[i * 2] = true;
    frame();
    TEST_ASSERT(!profile_is_unlocked(P, BC_V_LIQUIDATION));
    g->vouchers_owned[1] = true;
    frame();
    only(BC_V_LIQUIDATION);
    g->base_hand_size = 6;
    frame();
    TEST_ASSERT(!profile_is_unlocked(P, BC_V_PALETTE));
    g->base_hand_size = 5;
    frame();
    only(BC_V_PALETTE);
    static const int antes[3][2] = { { 4, BC_J_RING_MASTER }, { 8, BC_J_FLOWER_POT }, { 12, BC_V_PETROGLYPH } };
    for (int i = 0; i < 3; i++)
    {
        g->ante = antes[i][0] - 1;
        frame();
        TEST_ASSERT(!profile_is_unlocked(P, antes[i][1]));
        g_seedrun.ante_offset = 1;                      // the Boss is beaten: the game counts the next ante from here
        frame();
        only(antes[i][1]);
    }

    TEST_CASE();                                        // Jokers held
    joker(JOKER_TYPE_JOKER, CARD_EDITION_POLYCHROME);
    joker(JOKER_TYPE_JOLLY_JOKER, CARD_EDITION_FOIL);
    frame();
    TEST_ASSERT(!profile_is_unlocked(P, BC_J_BOOTSTRAPS));
    joker(JOKER_TYPE_ZANY_JOKER, CARD_EDITION_POLYCHROME);
    frame();
    only(BC_J_BOOTSTRAPS);
    for (int i = 0; i < 4; i++) joker(JOKER_TYPE_JOLLY_JOKER, 1 + i % 2);
    joker(JOKER_TYPE_JOLLY_JOKER, CARD_EDITION_BASE);
    frame();
    TEST_ASSERT(!profile_is_unlocked(P, BC_V_GLOW_UP));
    joker(JOKER_TYPE_JOLLY_JOKER, CARD_EDITION_NEGATIVE);
    frame();
    only(BC_V_GLOW_UP);
}

static void t_discoveries(void)
{
    TEST_CASE();
    fresh_run();
    joker(JOKER_TYPE_ZANY_JOKER, CARD_EDITION_NEGATIVE);
    frame();
    TEST_ASSERT(profile_is_discovered(P, BC_J_ZANY) && profile_is_discovered(P, BC_E_NEGATIVE) && !profile_is_discovered(P, BC_E_BASE));
    BalaState *st = seedrun_state(g);
    TEST_ASSERT(!st->undiscovered[BC_E_NEGATIVE] && st->undiscovered[BC_E_FOIL]);       // Negative Tag may come, Foil Tag not yet
    TEST_ASSERT(st->locked[BC_J_BLUEPRINT] && !st->locked[BC_J_ZANY]);

    TEST_CASE();                                        // tags and collection size: 2 + 18 = 20
    fresh_run();
    for (int i = 0; i < 17; i++) tag_add(g, i, GAME_POKER_HAND_PAIR);
    TEST_ASSERT(!profile_is_unlocked(P, BC_B_BLUE));
    TEST_ASSERT(!profile_is_discovered(P, BC_B_BLUE));
    tag_add(g, 17, GAME_POKER_HAND_PAIR);
    TEST_ASSERT(profile_is_unlocked(P, BC_B_BLUE) && profile_is_discovered(P, BC_B_BLUE));

    static const struct { int count, deck; } amounts[] = { { 50, BC_B_YELLOW }, { 75, BC_B_GREEN }, { 100, BC_B_BLACK } };
    int total = 21, next = BC_J_GREEDY_JOKER;           // Blue Deck counts itself
    for (int i = 0; i < 3; i++)
    {
        while (total < amounts[i].count)
        {
            TEST_ASSERT(!profile_is_unlocked(P, amounts[i].deck));
            unlocks_discover(g, next++);
            total++;
        }
        TEST_ASSERT(profile_is_unlocked(P, amounts[i].deck));
        total++;                                        // the opened deck
    }

    TEST_CASE();
    fresh_run();
    for (int i = 0; i < TAROT_TYPE_COUNT; i++)
    {
        TEST_ASSERT(!profile_is_unlocked(P, BC_J_CARTOMANCER));
        unlocks_discover(g, seedrun_item_center(ITEM_TYPE_TAROT, i));
    }
    only(BC_J_CARTOMANCER);
    for (int i = 0; i < PLANET_TYPE_COUNT; i++)
    {
        TEST_ASSERT(!profile_is_unlocked(P, BC_J_ASTRONOMER));
        unlocks_discover(g, seedrun_item_center(ITEM_TYPE_PLANET, i));
    }
    only(BC_J_ASTRONOMER);
}

// ---------- the real game events ----------

static void start_round(void)
{
    fresh_run();
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);
    settle();
}

static void set_hand_card(int i, int rank, int suit)
{
    g->hand.cards[i]->rank = rank;
    g->hand.cards[i]->suit = suit;
}

static void select_first(int n)
{
    for (int i = 0; i < g->hand.card_count; i++) g->hand.cards[i]->selected = i < n;
    struct Card *cards[5];
    int scoring[5], scoring_count;
    for (int i = 0; i < n; i++) cards[i] = g->hand.cards[i];
    g->selected_cards_count = n;
    g->current_poker_hand = game_get_selected_poker_hand(cards, n, scoring, &scoring_count);
    g->current_base_chips = g->poker_hand_base_chips[g->current_poker_hand];
    g->current_base_mult = g->poker_hand_base_mult[g->current_poker_hand];
}

static void play(int n)
{
    select_first(n);
    g->current_hands--;
    automated_event_set(AUTOMATED_EVENT_SCORE, 0);
    settle();
}

static void t_hands(void)
{
    TEST_CASE();                                        // counters of one hand and one discard
    start_round();
    set_hand_card(0, CARD_RANK_KING, CARD_SUIT_HEARTS);
    set_hand_card(1, CARD_RANK_KING, CARD_SUIT_CLUBS);
    set_hand_card(2, CARD_RANK_2, CARD_SUIT_CLUBS);
    play(3);
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_HANDS_PLAYED], 1);
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_CARDS_PLAYED], 3);
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_FACES_PLAYED], 2);
    TEST_ASSERT(!profile_is_unlocked(P, BC_J_SHOOT_THE_MOON) && !profile_is_unlocked(P, BC_J_OOPS));
    select_first(4);
    game_discard_selected_cards();
    settle();
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_CARDS_DISCARDED], 4);

    TEST_CASE();                                        // state_events.lua:379: The Hook goes through the same discard
    fresh_run();
    g->blind = GAME_BLIND_LARGE + 1;
    g->current_blinds[2] = g_blind_types[GAME_BLIND_HOOK];
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);
    settle();
    play(1);
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_CARDS_DISCARDED], 2);

    TEST_CASE();
    start_round();
    for (int i = 0; i < 5; i++) g->hand.cards[i]->enhancement = CARD_ENHANCEMENT_GOLD;
    play(5);
    only(BC_J_TICKET);
    start_round();
    for (int i = 0; i < 4; i++) set_hand_card(i, CARD_RANK_7, i < 3 ? CARD_SUIT_CLUBS : CARD_SUIT_HEARTS);
    play(4);
    TEST_ASSERT(!profile_is_unlocked(P, BC_J_SEEING_DOUBLE));
    start_round();
    for (int i = 0; i < 4; i++) set_hand_card(i, CARD_RANK_7, i < 3 ? CARD_SUIT_CLUBS : CARD_SUIT_HEARTS);
    g->hand.cards[3]->enhancement = CARD_ENHANCEMENT_WILD;
    play(4);
    only(BC_J_SEEING_DOUBLE);

    TEST_CASE();                                        // no Hearts left outside the played hand
    start_round();
    for (int i = 0; i < 52; i++) if (deck_card(i)->suit == CARD_SUIT_HEARTS) deck_card(i)->suit = CARD_SUIT_SPADES;
    g->hand.cards[0]->suit = CARD_SUIT_HEARTS;
    play(1);
    only(BC_J_SHOOT_THE_MOON);

    TEST_CASE();                                        // chips of one hand: 1e4, 1e6, 1e8
    static const struct { double chips; int center; } scores[] = { { 1e4, BC_J_OOPS }, { 1e6, BC_J_IDOL }, { 1e8, BC_J_STUNTMAN } };
    for (int i = 0; i < 3; i++)
    {
        unlocks_hand_scored(g, scores[i].chips - 0.5);
        TEST_ASSERT(!profile_is_unlocked(P, scores[i].center));
        unlocks_hand_scored(g, scores[i].chips);
        only(scores[i].center);
    }
    start_round();
    g->poker_hand_base_chips[GAME_POKER_HAND_HIGH_CARD] = 20000;
    play(1);
    TEST_ASSERT_EQ_INT(g->sub_stage, GAME_SUBSTAGE_INGAME_WON);
    TEST_ASSERT_EQ_INT(P->blinds_discovered, 1u << GAME_BLIND_SMALL);
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_ONE_HAND_STREAK], 1);
    TEST_ASSERT(!profile_is_unlocked(P, BC_J_HANGING_CHAD) && !profile_is_unlocked(P, BC_J_MATADOR));     // not a Boss
    only(BC_J_OOPS);

    TEST_CASE();                                        // discards
    start_round();
    for (int i = 0; i < 5; i++) set_hand_card(i, CARD_RANK_JACK, i % 4);
    select_first(5);
    game_discard_selected_cards();
    only(BC_J_HIT_THE_ROAD);
    for (int low = 0; low <= 1; low++)
    {
        start_round();
        for (int i = 0; i < 5; i++) set_hand_card(i, CARD_RANK_10 - 1 + low + i, CARD_SUIT_SPADES);
        select_first(5);
        game_discard_selected_cards();
        TEST_ASSERT_EQ_INT(profile_is_unlocked(P, BC_J_BRAINSTORM), low);    // 9 to K does not, 10 to A does
    }
    only(BC_J_BRAINSTORM);
}

static void t_round_wins(void)
{
    TEST_CASE();                                        // Boss beaten: one hand, all discards, High Card last
    for (int discards = 0; discards <= 1; discards++)
    {
        fresh_run();
        g->blind = GAME_BLIND_LARGE + 1;
        g->current_blinds[2] = g_blind_types[GAME_BLIND_GOAD];
        game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);
        settle();
        g->poker_hand_base_chips[GAME_POKER_HAND_HIGH_CARD] = 20000;
        if (discards) { select_first(1); game_discard_selected_cards(); settle(); }
        play(1);
        TEST_ASSERT_EQ_INT(profile_is_unlocked(P, BC_J_MATADOR), !discards);
        TEST_ASSERT_EQ_INT(P->blinds_discovered, 1u << GAME_BLIND_GOAD);
        only(BC_J_HANGING_CHAD);
    }
    fresh_run();
    P->counters[PROFILE_ONE_HAND_STREAK] = 4;
    g->hands_played_in_round = 2;
    unlocks_round_won(g, true);
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_ONE_HAND_STREAK], 0);
    P->counters[PROFILE_ONE_HAND_STREAK] = 4;
    g->hands_played_in_round = 1;
    unlocks_round_won(g, true);
    only(BC_J_TROUBADOUR);

    TEST_CASE();                                        // interest at its cap, ten rounds in a row
    P->counters[PROFILE_INTEREST_STREAK] = 9;
    g->wealth = 24;
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_WON);
    automated_event_push(AUTOMATED_EVENT_CASH_OUT, 0);
    settle();
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_INTEREST_STREAK], 0);
    P->counters[PROFILE_INTEREST_STREAK] = 9;
    g->wealth = 25;
    automated_event_push(AUTOMATED_EVENT_CASH_OUT, 0);
    settle();
    only(BC_V_MONEY_TREE);
}

static void stock(int slot, enum ItemType type, int subtype)
{
    struct Item *item = &g->shop.items[slot];
    memset(item, 0, sizeof(*item));
    item->type = type;
    item->available = true;
    if (type == ITEM_TYPE_JOKER) item->info.joker.type = subtype;
    if (type == ITEM_TYPE_TAROT) item->info.tarot.type = subtype;
    if (type == ITEM_TYPE_PLANET) item->info.planet.type = subtype;
    g->highlighted_item = slot;
}

static void t_shop(void)
{
    TEST_CASE();
    start_round();
    win_blind();
    settle();
    g->wealth = 1000;
    uint32_t spent = 0;
    static const struct { enum ItemType type; enum ProfileCounter counter; } goods[] =
        { { ITEM_TYPE_TAROT, PROFILE_TAROTS_BOUGHT }, { ITEM_TYPE_PLANET, PROFILE_PLANETS_BOUGHT }, { ITEM_TYPE_CARD, PROFILE_CARDS_BOUGHT } };
    for (int i = 0; i < 3; i++)
    {
        stock(0, goods[i].type, 1);
        spent += game_util_get_shop_item_buy_price(0);
        TEST_ASSERT(game_shop_buy_highlighted_item(false));
        settle();
        TEST_ASSERT_EQ_INT(P->counters[goods[i].counter], 1);
        TEST_ASSERT_EQ_INT(P->counters[PROFILE_SHOP_DOLLARS], spent);
    }
    frame();
    TEST_ASSERT(profile_is_discovered(P, BC_C_MAGICIAN) && profile_is_discovered(P, BC_C_MERCURY) && profile_is_discovered(P, BC_E_BASE));

    spent += game_util_get_reroll_cost();
    game_shop_reroll();
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_REROLLS], 1);
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_SHOP_DOLLARS], spent);

    g->shop.total_vouchers = 1;
    g->shop.vouchers[0].available = true;
    g->shop.vouchers[0].type = VOUCHER_BLANK;
    g->highlighted_item = 0;
    P->counters[PROFILE_BLANK_REDEEMS] = 9;
    int wealth = g->wealth;
    TEST_ASSERT(game_buy_voucher());
    spent += wealth - g->wealth;
    TEST_ASSERT_EQ_INT(P->counters[PROFILE_SHOP_DOLLARS], spent);
    TEST_ASSERT(profile_is_discovered(P, BC_V_BLANK) && profile_is_unlocked(P, BC_V_ANTIMATTER));

    TEST_CASE();                                        // packs: the last pick counts, a skip does not
    static const int packs[2][3] = { { BOOSTER_PACK_TYPE_ARCANA, PROFILE_TAROT_PACKS, BC_P_ARCANA_NORMAL_2 },
                                     { BOOSTER_PACK_TYPE_CELESTIAL, PROFILE_PLANET_PACKS, BC_P_CELESTIAL_NORMAL_2 } };
    for (int i = 0; i < 2; i++)
        for (int skip = 1; skip >= 0; skip--)
        {
            g->shop.boosters[0].available = true;
            g->shop.boosters[0].free_override = false;
            g->shop.boosters[0].booster.type = packs[i][0];
            g->shop.boosters[0].booster.size = BOOSTER_PACK_SIZE_NORMAL;
            g->shop.boosters[0].booster.image = 1;
            g->highlighted_item = 0;
            g->input_focused_zone = INPUT_FOCUSED_ZONE_SHOP_BOOSTERS;
            TEST_ASSERT(game_buy_booster());
            settle();
            spent += 4;
            TEST_ASSERT_EQ_INT(P->counters[PROFILE_SHOP_DOLLARS], spent);
            TEST_ASSERT(profile_is_discovered(P, packs[i][2]));
            if (skip) game_finish_booster_pack();
            else
            {
                struct Item *item = &g->shop.booster_items[0];
                if (packs[i][0] == BOOSTER_PACK_TYPE_ARCANA) item->info.tarot.type = TAROT_TYPE_HERMIT;       // needs no target
                int center = seedrun_item_card(item).center;
                g->highlighted_item = 0;
                g->input_focused_zone = INPUT_FOCUSED_ZONE_BOOSTER_ITEMS;
                TEST_ASSERT(game_use_booster_item());
                settle();
                TEST_ASSERT(profile_is_discovered(P, center));      // used from the pack, never held
            }
            TEST_ASSERT_EQ_INT(P->counters[packs[i][1]], !skip);
        }

    TEST_CASE();                                        // sales
    joker(JOKER_TYPE_JOKER, CARD_EDITION_BASE);
    g->highlighted_item = 0;
    game_sell_joker();
    settle();
    TEST_ASSERT(P->counters[PROFILE_JOKERS_SOLD] == 1 && P->counters[PROFILE_CARDS_SOLD] == 1);
    g->highlighted_item = 0;
    game_sell_consumable();
    settle();
    TEST_ASSERT(P->counters[PROFILE_JOKERS_SOLD] == 1 && P->counters[PROFILE_CARDS_SOLD] == 2);
}

// ---------- runs that end ----------

static void end_run(bool won) { game_go_to_stage(GAME_STAGE_INGAME, won ? GAME_SUBSTAGE_INGAME_WON_END : GAME_SUBSTAGE_INGAME_LOST_END); }

static void at_the_end(int deck, int stake)
{
    fresh_run();
    g->selected_deck = deck;
    g->selected_stake = stake;
    g->ante = 8;
    g->blind = GAME_BLIND_LARGE + 1;
    g->round = 24;
    g->max_jokers = 5;
    for (int i = 1; i < GAME_POKER_HAND_COUNT; i++) g->stats.poker_hands_played[i] = 1;
}

static void t_wins(void)
{
    TEST_CASE();
    static const struct { int center, hand; } never[] = { { BC_J_DUO, GAME_POKER_HAND_PAIR }, { BC_J_TRIO, GAME_POKER_HAND_THREE_OF_A_KIND },
        { BC_J_FAMILY, GAME_POKER_HAND_FOUR_OF_A_KIND }, { BC_J_ORDER, GAME_POKER_HAND_STRAIGHT }, { BC_J_TRIBE, GAME_POKER_HAND_FLUSH } };
    at_the_end(DECK_RED, STAKE_WHITE);
    end_run(true);
    for (int i = 0; i < 5; i++) TEST_ASSERT(!profile_is_unlocked(P, never[i].center));
    TEST_ASSERT(!profile_is_unlocked(P, BC_J_INVISIBLE) && !profile_is_unlocked(P, BC_J_WEE));
    only(BC_J_BLUEPRINT);
    for (int i = 0; i < 5; i++)
    {
        at_the_end(DECK_RED, STAKE_WHITE);
        g->stats.poker_hands_played[never[i].hand] = 0;
        end_run(true);
        for (int k = 0; k < 5; k++) TEST_ASSERT_EQ_INT(profile_is_unlocked(P, never[k].center), k == i);
    }
    at_the_end(DECK_RED, STAKE_WHITE);
    g->max_jokers = 4;
    end_run(true);
    only(BC_J_INVISIBLE);
    for (int round = 12; round <= 19; round++)
    {
        at_the_end(DECK_RED, STAKE_WHITE);
        g->round = round;
        end_run(true);
        TEST_ASSERT_EQ_INT(profile_is_unlocked(P, BC_J_WEE), round <= 18);
        TEST_ASSERT_EQ_INT(profile_is_unlocked(P, BC_J_MERRY_ANDY), round <= 12);
    }

    TEST_CASE();                                        // most Jokers held at once, kept in the save
    fresh_run();
    for (int i = 0; i < 5; i++) joker(JOKER_TYPE_JOKER, CARD_EDITION_BASE);
    frame();
    for (int i = 0; i < 3; i++) game_remove_joker(0);
    frame();
    TEST_ASSERT_EQ_INT(g->max_jokers, 5);
    game_save_checkpoint();
    TEST_ASSERT(!profile_is_unlocked(P, BC_J_THROWBACK));
    TEST_ASSERT(game_continue_run());
    TEST_ASSERT_EQ_INT(g->max_jokers, 5);
    only(BC_J_THROWBACK);

    TEST_CASE();                                        // decks opened by a deck or a stake
    static const struct { int won, opened; } decks[] = { { DECK_RED, BC_B_MAGIC }, { DECK_BLUE, BC_B_NEBULA }, { DECK_YELLOW, BC_B_GHOST },
        { DECK_GREEN, BC_B_ABANDONED }, { DECK_BLACK, BC_B_CHECKERED } };
    for (int i = 0; i < 5; i++)
    {
        at_the_end(decks[i].won, STAKE_WHITE);
        end_run(true);
        for (int k = 0; k < 5; k++) TEST_ASSERT_EQ_INT(profile_is_unlocked(P, decks[k].opened), k == i);
        TEST_ASSERT(!profile_is_unlocked(P, BC_B_ZODIAC));
    }
    static const struct { int stake, opened; } stakes[] = { { STAKE_RED, BC_B_ZODIAC }, { STAKE_GREEN, BC_B_PAINTED }, { STAKE_BLACK, BC_B_ANAGLYPH },
        { STAKE_BLUE, BC_B_PLASMA }, { STAKE_ORANGE, BC_B_ERRATIC } };
    for (int stake = 0; stake < STAKE_COUNT; stake++)
    {
        at_the_end(DECK_PAINTED, stake);
        end_run(true);
        for (int k = 0; k < 5; k++) TEST_ASSERT_EQ_INT(profile_is_unlocked(P, stakes[k].opened), stake >= stakes[k].stake);
        TEST_ASSERT_EQ_INT(P->deck_stake_won[DECK_PAINTED], stake + 1);
        TEST_ASSERT_EQ_INT(P->deck_stake_won[DECK_RED], 0);
    }

    TEST_CASE();                                        // game.lua:3586: only a loss up to Ante 8 is one
    at_the_end(DECK_RED, STAKE_WHITE);
    end_run(false);
    TEST_ASSERT(P->counters[PROFILE_LOSSES] == 1 && P->runs == 1 && P->wins == 0);
    g->endless = true;
    g->ante = 10;
    end_run(false);
    TEST_ASSERT(P->counters[PROFILE_LOSSES] == 1 && P->runs == 1 && P->best_ante == 10);
}

// T-S1-093, state_events.lua:2 and misc_functions.lua:1022
static void t_no_credit(void)
{
    for (int won = 0; won <= 1; won++)
    {
        TEST_CASE();
        profile_init(P);
        struct Profile before = *P;
        game_new_run(DECK_RED, STAKE_GOLD, "TYPED");
        g->ante = 8;
        joker(JOKER_TYPE_JOKER, CARD_EDITION_BASE);
        frame();
        end_run(won);
        TEST_ASSERT_EQ_INT(memcmp(&before, P, sizeof(before)), 0);

        TEST_CASE();                                    // a challenge sets the best ante and, won, its own mark
        before.tutorial = P->tutorial = PROFILE_TUTORIAL_DONE;
        game_new_challenge_run(6, 77);
        g->ante = 7;
        frame();
        end_run(won);
        before.best_ante = 7;
        if (won) before.challenges_done = 1u << 6;
        TEST_ASSERT_EQ_INT(memcmp(&before, P, sizeof(before)), 0);
    }
}

// T-S1-094, misc_functions.lua:1121 set_challenge_unlock
static void t_challenges(void)
{
    TEST_CASE();
    profile_init(P);
    for (int i = 0; i < 4; i++) profile_record_run(P, true, 8, i, STAKE_WHITE);
    profile_record_run(P, true, 8, DECK_RED, STAKE_RED);            // the same deck again
    profile_record_run(P, false, 8, DECK_BLACK, STAKE_WHITE);       // not a win
    TEST_ASSERT_EQ_INT(P->challenges_open, 0);
    profile_record_run(P, true, 8, DECK_BLACK, STAKE_WHITE);
    TEST_ASSERT_EQ_INT(P->challenges_open, 5);
    for (int i = 0; i < CHALLENGE_COUNT; i++)
    {
        profile_record_challenge(P, i);
        profile_record_challenge(P, i);                             // twice counts once
        TEST_ASSERT_EQ_INT(P->challenges_open, MIN(CHALLENGE_COUNT, i + 1 + 5));
    }
    profile_init(P);
    profile_unlock_all(P);
    TEST_ASSERT_EQ_INT(P->challenges_open, CHALLENGE_COUNT);
    profile_record_challenge(P, 0);
    TEST_ASSERT_EQ_INT(P->challenges_open, CHALLENGE_COUNT);
}

// T-S1-097. The oracle ran start_run with an incomplete tutorial (seed TUTORIAL, Red Deck, White Stake, new profile)
static void t_tutorial(void)
{
    TEST_CASE();
    profile_init(P);
    unlocks_set_profile(P);
    game_new_random_run(DECK_RED, STAKE_WHITE, 5);
    TEST_ASSERT_STR_EQ(pr_get_seed(), "TUTORIAL");
    TEST_ASSERT(!g->seeded);
    TEST_ASSERT_STR_EQ(start_text(), "bl_hook v_grabber tag_handy tag_garbage");

    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);
    settle();
    frame();
    static const char *const hand[] = { "S_K", "H_Q", "S_J", "H_9", "C_9", "D_7", "H_5", "D_2" };
    TEST_ASSERT_EQ_INT(g->hand.card_count, 8);
    for (int i = 0; i < 8; i++)             // the order of equal ranks is scoring-052
    {
        bool found = false;
        for (int k = 0; k < g->hand.card_count; k++) found |= strcmp(bala_cards[seedrun_card_front(g->hand.cards[k])], hand[i]) == 0;
        TEST_ASSERT(found);
    }

    win_blind();
    TEST_ASSERT_STR_EQ(shop_text(), "c_empress j_joker v_grabber p_buffoon_normal_2 p_standard_normal_3");
    TEST_ASSERT(game_util_get_shop_item_buy_price(0) == 3 && game_util_get_shop_item_buy_price(1) == 2);
    TEST_ASSERT(game_util_get_shop_booster_buy_price(0) == 7 && game_util_get_shop_booster_buy_price(1) == 7);
    frame();
    TEST_ASSERT_EQ_INT(game_util_get_shop_booster_buy_price(0), 7);
    g->wealth = 500;
    joker(JOKER_TYPE_JOKER, CARD_EDITION_BASE);
    g->highlighted_item = 0;
    game_sell_joker();                                              // card.lua:1646
    settle();
    TEST_ASSERT_EQ_INT(g->jokers.joker_count, 1);
    game_remove_joker(0);
    game_shop_reroll();
    s_text[0] = '\0';
    add_singles();
    TEST_ASSERT_STR_EQ(s_text, "c_sun c_uranus");

    game_go_to_stage(GAME_STAGE_BLINDS, GAME_SUBSTAGE_BLINDS_DEFAULT);
    frame();
    TEST_ASSERT(!unlocks_tutorial_pending(P) && !(P->tutorial & PROFILE_TUTORIAL_DONE));
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);
    settle();
    frame();
    TEST_ASSERT(P->tutorial & PROFILE_TUTORIAL_DONE);
    win_blind();
    TEST_ASSERT_STR_EQ(shop_text(), "j_delayed_grat j_chaos v_grabber p_arcana_normal_2 p_arcana_jumbo_1");
    TEST_ASSERT(game_util_get_shop_booster_buy_price(0) == 4 && game_util_get_shop_booster_buy_price(1) == 6);

    TEST_CASE();                                                    // the next run is an ordinary one
    game_new_random_run(DECK_RED, STAKE_WHITE, 5);
    TEST_ASSERT(strcmp(pr_get_seed(), "TUTORIAL") != 0);

    TEST_CASE();                                                    // lost in the first blind: it starts again
    profile_init(P);
    game_new_random_run(DECK_RED, STAKE_WHITE, 5);
    end_run(false);
    game_new_random_run(DECK_RED, STAKE_WHITE, 6);
    TEST_ASSERT_STR_EQ(pr_get_seed(), "TUTORIAL");

    TEST_CASE();                                                    // typing that seed is a normal seeded run
    game_new_run(DECK_RED, STAKE_WHITE, "TUTORIAL");
    TEST_ASSERT_STR_EQ(start_text(), "bl_hook v_hieroglyph tag_skip tag_boss");
    P->tutorial = PROFILE_TUTORIAL_SHOP | PROFILE_TUTORIAL_BIG_BLIND;
    unlocks_check_career(P);                                        // game.lua:1531
    TEST_ASSERT(P->tutorial & PROFILE_TUTORIAL_DONE);
}

int test_unlocks(void)
{
    g_test_failures = 0;
    P = game_get_profile();
    struct Profile profile = *P;
    struct Settings settings = g_settings;
    memset(&g_settings, 0, sizeof(g_settings));
    g_settings.hands = 4;
    g_settings.discards = 3;
    g_settings.wealth = 4;
    g_settings.hand_size = 8;
    g_settings.joker_slots = 5;
    g_settings.consumable_slots = 2;
    g_settings.shop_item_slots = g_settings.shop_booster_slots = 2;
    g_settings.ante_score_scaling = g_settings.speed = 1;

    t_new_profile();
    t_fresh_shops();
    t_career();
    t_run_state();
    t_discoveries();
    t_hands();
    t_round_wins();
    t_shop();
    t_wins();
    t_no_credit();
    t_challenges();
    t_tutorial();

    unlocks_set_profile(NULL);
    game_delete_save();
    remove(PROFILE_FILE_NAME);
    *P = profile;
    g_settings = settings;
    memset(&g_game_state, 0, sizeof(g_game_state));
    event_init();
    return g_test_failures;
}
