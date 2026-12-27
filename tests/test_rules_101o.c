// tests/test_rules_101o.c -- the rules 1.0.1o has and 1.0.0n / 1.0.1f had not. Every case cites the 1.0.1o Lua line.

#include "tests.h"
#include <stdlib.h>
#include "../src/global.h"
#include "../src/core/save.h"
#include "../src/core/profile.h"
#include "../src/core/seedrun.h"
#include "../src/core/jokers.h"
#include "../src/core/stakes.h"
#include "../src/core/vouchers.h"

extern int g_automated_event_stack_pos;
void game_new_random_run(int deck, int stake, uint32_t entropy);
void game_start_shop(bool init);

static struct GameState *const g = &g_game_state;

// A run in its Small Blind with no jokers and no cards
static void start(const char *seed, int stake)
{
    memset(g, 0, sizeof(*g));
    event_init();
    automated_event_clear();
    game_new_run(DECK_RED, stake, seed);
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);
    automated_event_clear();
    g->hand.card_count = g->full_deck.card_count = g->current_deck.card_count = 0;
    g->jokers.joker_count = g->consumables.item_count = 0;
    g->wealth = 20;
}

static struct Joker *joker(int type)
{
    struct Joker j;
    memset(&j, 0, sizeof(j));
    j.type = (uint8_t)type;
    game_add_joker(&j);
    return &g->jokers.jokers[g->jokers.joker_count - 1];
}

static struct Card *deck_card(int rank, int suit)
{
    struct Card *c = game_set_new_card();
    memset(c, 0, sizeof(*c));
    c->rank = (uint8_t)rank;
    c->suit = (uint8_t)suit;
    game_add_card_to_full_deck(c);
    return c;
}

static struct Card *card(int rank, int suit, bool played)
{
    struct Card *c = deck_card(rank, suit);
    c->selected = played;
    game_add_card_to_hand(c);
    return c;
}

static void run_events(bool until_scored)
{
    double before = g->score;
    int step = 0;
    while (g_automated_event_stack_pos >= 0 && step++ < 400000 && !(until_scored && g->score != before)) automated_event_run();
    TEST_ASSERT(step < 400000);
}

// Plays the selected cards and returns the score; the round goes on to its end when `to_end`
static double play(bool to_end)
{
    double before = g->score;
    g->selected_cards_count = 0;
    for (int i = 0; i < g->hand.card_count; i++) g->selected_cards_count += g->hand.cards[i]->selected;
    automated_event_set(AUTOMATED_EVENT_SCORE, 0);
    run_events(true);
    double gained = g->score - before;
    if (to_end) run_events(false);
    return gained;
}

static void pair_of_7s(void)    // 24 chips x 2
{
    card(CARD_RANK_7, CARD_SUIT_SPADES, true);
    card(CARD_RANK_7, CARD_SUIT_HEARTS, true);
}

static void win_with_pair(void)
{
    pair_of_7s();
    g->score = 1e6;
    play(true);
}

// ---------- Run seeds and the profile ----------

static void t_gold_seed(void)
{
    static const char *const seeds[] = { "ABCD1234", "7LB2WVPK", "TESTSEED", "ZZZZZZZZ", "11111111", "K9QF7M3X" };
    uint8_t won[JOKER_TYPE_COUNT] = { 0 };
    char a[SEEDRUN_SEED_LEN + 1], b[SEEDRUN_SEED_LEN + 1];

    // misc_functions.lua:248 get_first_legendary is the joker the run's first Soul makes
    TEST_CASE();
    for (int i = 0; i < 6; i++)
    {
        struct Item item;
        start(seeds[i], STAKE_WHITE);
        seedrun_create_item(g, BTYPE_JOKER, true, BALA_NIL, false, BC_NONE, "sou", &item);
        TEST_ASSERT_EQ_INT(seedrun_first_legendary(seeds[i]), item.info.joker.type);
    }

    // misc_functions.lua:219-246: with some Legendaries won on Gold, the first Legendary is one of the others
    TEST_CASE();
    won[JOKER_TYPE_CANIO] = won[JOKER_TYPE_PARKEO] = STAKE_GOLD + 1;
    won[JOKER_TYPE_CHICOT] = STAKE_GOLD;    // only on Orange: still wanted
    bool seen[JOKER_TYPE_COUNT] = { false };
    int rerolled = 0;
    for (int i = 0; i < 300; i++)
    {
        seedrun_random_seed(i * 0.7131, STAKE_GOLD, won, a);
        TEST_ASSERT_EQ_INT(strlen(a), 8);
        TEST_ASSERT_EQ_INT(strspn(a, "123456789ABCDEFGHIJKLMNPQRSTUVWXYZ"), 8);     // never 0 or O
        TEST_ASSERT(won[seedrun_first_legendary(a)] <= STAKE_GOLD);
        seen[seedrun_first_legendary(a)] = true;
        seedrun_random_seed(i * 0.7131, STAKE_ORANGE, won, b);                      // below Gold: no choice made
        rerolled += won[seedrun_first_legendary(b)] > STAKE_GOLD;
    }
    TEST_ASSERT(seen[JOKER_TYPE_TRIBOULET] && seen[JOKER_TYPE_YORICK] && seen[JOKER_TYPE_CHICOT]);
    TEST_ASSERT(rerolled > 60 && rerolled < 180);   // 2 of 5

    // None or all won: the plain random seed, as on the lower stakes
    TEST_CASE();
    for (int all = 0; all < 2; all++)
    {
        memset(won, all ? STAKE_GOLD + 1 : 0, sizeof(won));
        seedrun_random_seed(12.5, STAKE_GOLD, won, a);
        seedrun_random_seed(12.5, STAKE_WHITE, won, b);
        TEST_ASSERT_STR_EQ(a, b);
    }
}

static void t_joker_wins(void)
{
    // misc_functions.lua:1047 set_joker_win: the highest stake is kept
    TEST_CASE();
    struct Profile p, q;
    uint8_t buf[PROFILE_FILE_SIZE];
    profile_init(&p);
    start("WINS", STAKE_WHITE);
    joker(JOKER_TYPE_CANIO);
    profile_record_joker_wins(&p, &g->jokers, STAKE_GOLD);
    profile_record_joker_wins(&p, &g->jokers, STAKE_RED);
    TEST_ASSERT_EQ_INT(p.joker_stake_won[JOKER_TYPE_CANIO], STAKE_GOLD + 1);
    TEST_ASSERT_EQ_INT(p.joker_stake_won[JOKER_TYPE_YORICK], 0);
    TEST_ASSERT(profile_serialize(&p, buf, sizeof(buf)));
    TEST_ASSERT(profile_deserialize(&q, buf, sizeof(buf)));
    TEST_ASSERT_EQ_INT(q.joker_stake_won[JOKER_TYPE_CANIO], STAKE_GOLD + 1);

    // state_events.lua:2: a typed seed or a challenge records nothing, a random run does
    TEST_CASE();
    const struct Profile *profile = game_get_profile();
    for (int random = 0; random < 2; random++)
    {
        memset(g, 0, sizeof(*g));
        event_init();
        automated_event_clear();
        if (random) game_new_random_run(DECK_RED, STAKE_GREEN, 12345);
        else game_new_run(DECK_RED, STAKE_GREEN, "TYPED");
        TEST_ASSERT_EQ_INT(g->seeded, !random);
        joker(JOKER_TYPE_HOLOGRAM);
        game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_WON_END);
        TEST_ASSERT_EQ_INT(profile->joker_stake_won[JOKER_TYPE_HOLOGRAM], random ? STAKE_GREEN + 1 : 0);
    }
}

// ---------- Shop ----------

static void t_first_shop_buffoon(void)
{
    // common_events.lua:1945; the art is what 1.0.1o itself shows for these seeds (math.random after the last
    // seeded draw, 3 draws per Card and 1 per start_materialize: card.lua:47, 4335)
    static const struct { const char *seed; int deck, image; } runs[] =
    {
        { "ABCD1234", DECK_RED, 0 }, { "ABCD1234", DECK_GHOST, 1 }, { "7LB2WVPK", DECK_ZODIAC, 0 }, { "8H4TNWLC", DECK_ZODIAC, 1 },
        { "G3ZJ5PDS", DECK_RED, 0 }, { "9YRG2TLE", DECK_RED, 1 }, { "1A2B3C4D", DECK_RED, 1 }, { "2BVL9EGY", DECK_RED, 0 },
    };
    int again = 0;
    for (int i = 0; i < 8; i++)
    {
        TEST_CASE();
        memset(g, 0, sizeof(*g));
        event_init();
        automated_event_clear();
        game_new_run(runs[i].deck, STAKE_WHITE, runs[i].seed);
        TEST_ASSERT(!g_seedrun.first_shop_buffoon);
        game_go_to_stage(GAME_STAGE_SHOP, GAME_SUBSTAGE_SHOP_MAIN);
        TEST_ASSERT_EQ_INT(g->shop.boosters[0].booster.type, BOOSTER_PACK_TYPE_BUFFOON);
        TEST_ASSERT_EQ_INT(g->shop.boosters[0].booster.size, BOOSTER_PACK_SIZE_NORMAL);
        TEST_ASSERT_EQ_INT(g->shop.boosters[0].booster.image, runs[i].image);

        // Once per run, also after a reload
        size_t n = save_serialized_size(g);
        uint8_t *buf = malloc(n);
        TEST_ASSERT(save_serialize(g, buf, n));
        g_seedrun.first_shop_buffoon = false;
        TEST_ASSERT(save_deserialize(g, buf, n));
        TEST_ASSERT(g_seedrun.first_shop_buffoon);
        free(buf);
        for (int k = 0; k < 5; k++)
        {
            seedrun_shop_pack(g, 0);
            again += g->shop.boosters[0].booster.type == BOOSTER_PACK_TYPE_BUFFOON;
        }
    }
    TEST_ASSERT(again < 20);    // 40 later packs, 1 in 11.5 is a Buffoon Pack
}

static void t_next_ante_rolled_at_cash_out(void)
{
    // button_callbacks.lua:2949-2954: before the shop after a Boss, not when it is left
    TEST_CASE();
    start("BOSSROLL", STAKE_WHITE);
    g->blind = GAME_BLIND_LARGE + 1;
    g->ante++;
    g->current_blinds[2] = g_blind_types[0];
    game_go_to_stage(GAME_STAGE_SHOP, GAME_SUBSTAGE_SHOP_MAIN);
    int boss = g->current_blinds[2].type, small = g->blind_tags[0].type, big = g->blind_tags[1].type;
    TEST_ASSERT(boss > GAME_BLIND_LARGE);
    game_go_to_stage(GAME_STAGE_BLINDS, GAME_SUBSTAGE_BLINDS_DEFAULT);
    TEST_ASSERT_EQ_INT(g->current_blinds[2].type, boss);
    TEST_ASSERT_EQ_INT(g->blind_tags[0].type, small);
    TEST_ASSERT_EQ_INT(g->blind_tags[1].type, big);
}

static void t_ancient_suit(void)
{
    // common_events.lua:2304: Ancient Joker never keeps its suit
    TEST_CASE();
    static BalaState st;
    bala_init(&st, 0, 1);
    bala_start_run(&st, "ANCIENT");
    for (int i = 0; i < 200; i++)
    {
        char before = st.ancient_suit;
        bala_end_round(&st, false);
        TEST_ASSERT(st.ancient_suit != before);
    }
}

static void t_riff_raff_after_madness(void)
{
    // card.lua:2503,2529: the joker Madness destroys still counts as owned when Riff-raff creates its two
    TEST_CASE();
    char seed[8];
    int created = 0;
    for (int n = 0; n < 60; n++)
    {
        snprintf(seed, sizeof(seed), "RIFF%d", n);
        start(seed, STAKE_WHITE);
        joker(JOKER_TYPE_MADNESS);
        joker(JOKER_TYPE_JOKER);
        joker(JOKER_TYPE_RIFF_RAFF)->eternal = true;
        g->blind = GAME_BLIND_SMALL;
        automated_event_set(AUTOMATED_EVENT_SELECT_BLIND, 0);
        run_events(false);
        TEST_ASSERT_EQ_INT(g->jokers.joker_count, 4);
        for (int i = 2; i < g->jokers.joker_count; i++, created++) TEST_ASSERT(g->jokers.jokers[i].type != JOKER_TYPE_JOKER);
    }
    TEST_ASSERT_EQ_INT(created, 120);
}

// Files of the earlier versions, byte for byte: magic, version, runs, wins, best ante, stake ceiling, (v2) Joker wins, checksum
static size_t old_profile(uint8_t *b, int version, int stake)
{
    size_t size = version == 1 ? PROFILE_FILE_SIZE_V1 : PROFILE_FILE_SIZE_V2;
    memset(b, 0, size);
    memcpy(b, "PSPLPROF", 8);
    b[8] = (uint8_t)version;
    b[12] = 9;
    b[16] = 7;
    b[20] = 11;
    b[24] = (uint8_t)stake;
    if (version == 2) b[28 + JOKER_TYPE_CANIO] = STAKE_GOLD + 1;
    uint32_t sum = save_checksum(b + 12, size - 16);
    for (int i = 0; i < 4; i++) b[size - 4 + i] = (uint8_t)(sum >> (8 * i));
    return size;
}

static void t_old_profile(void)
{
    // A profile from before unlocks still loads, and keeps everything open (owner decision)
    for (int version = 1; version <= 2; version++)
    {
        TEST_CASE();
        struct Profile p;
        uint8_t b[PROFILE_FILE_SIZE_V2];
        size_t size = old_profile(b, version, 3);
        memset(&p, 0xFF, sizeof(p));
        TEST_ASSERT(profile_deserialize(&p, b, size));
        TEST_ASSERT_EQ_INT(p.runs, 9);
        TEST_ASSERT_EQ_INT(p.wins, 7);
        TEST_ASSERT_EQ_INT(p.best_ante, 11);
        TEST_ASSERT_EQ_INT(p.joker_stake_won[JOKER_TYPE_CANIO], version == 2 ? STAKE_GOLD + 1 : 0);
        TEST_ASSERT_EQ_INT(p.deck_stake_won[DECK_RED], 3);
        for (int i = 0; i < BC_COUNT; i++) TEST_ASSERT(profile_is_unlocked(&p, i) && profile_is_discovered(&p, i));
        TEST_ASSERT(p.all_unlocked && p.challenges_open == CHALLENGE_COUNT);
        TEST_ASSERT(p.tutorial & PROFILE_TUTORIAL_DONE);        // T-S1-097: existing players have played it

        uint8_t pack[SAVEPACK_HEADER_SIZE + PROFILE_FILE_SIZE_V2 + SAVEPACK_TRAILER_SIZE] = "PSPLPACK";     // the savedata around it
        struct SavePackView view;
        pack[8] = SAVEPACK_VERSION;
        pack[12] = SAVEPACK_FLAG_HAS_PROFILE;
        pack[16] = (uint8_t)size;
        memcpy(pack + SAVEPACK_HEADER_SIZE, b, size);
        uint32_t sum = save_checksum(pack + 8, SAVEPACK_HEADER_SIZE - 8 + size);
        for (int i = 0; i < 4; i++) pack[SAVEPACK_HEADER_SIZE + size + i] = (uint8_t)(sum >> (8 * i));
        TEST_ASSERT(save_pack_decode(pack, sizeof(pack), &view));
        TEST_ASSERT(view.has_profile && view.profile_len == size);

        old_profile(b, version, STAKE_COUNT);                   // no such stake
        TEST_ASSERT(!profile_deserialize(&p, b, size));
        TEST_ASSERT(!profile_deserialize(&p, b, size - 1));
    }
}

// ---------- Scoring ----------

static void t_scoring_jokers(void)
{
    struct Joker *j;

    TEST_CASE();    // The Idol: X2 per scoring card of its rank and suit (card.lua:3127)
    start("IDOL", STAKE_WHITE);
    joker(JOKER_TYPE_THE_IDOL)->param1 = CARD_RANK_7 * 4 + CARD_SUIT_HEARTS;
    pair_of_7s();
    TEST_ASSERT_EQ_DBL(play(false), 24 * 2 * 2, 0);

    for (int enhanced = 15; enhanced <= 16; enhanced++)     // Driver's License: X3 from 16 (card.lua:3943)
    {
        TEST_CASE();
        start("LICENSE", STAKE_WHITE);
        joker(JOKER_TYPE_DRIVERS_LICENSE);
        pair_of_7s();
        for (int i = 0; i < enhanced; i++) deck_card(CARD_RANK_2, CARD_SUIT_CLUBS)->enhancement = CARD_ENHANCEMENT_BONUS;
        TEST_ASSERT_EQ_DBL(play(false), 24 * 2 * (enhanced == 16 ? 3 : 1), 0);
    }

    TEST_CASE();    // Raised Fist scores with the held card, so Red Seal and Mime repeat it (card.lua:3320)
    start("FIST", STAKE_WHITE);
    joker(JOKER_TYPE_RAISED_FIST);
    joker(JOKER_TYPE_MIME);
    pair_of_7s();
    card(CARD_RANK_3, CARD_SUIT_CLUBS, false)->seal = CARD_SEAL_RED;
    TEST_ASSERT_EQ_DBL(play(false), 24 * (2 + 3 * 6), 0);

    TEST_CASE();    // ... and a Steel card held before it multiplies first
    start("FIST", STAKE_WHITE);
    joker(JOKER_TYPE_RAISED_FIST);
    pair_of_7s();
    card(CARD_RANK_9, CARD_SUIT_CLUBS, false)->enhancement = CARD_ENHANCEMENT_STEEL;
    card(CARD_RANK_3, CARD_SUIT_CLUBS, false);
    TEST_ASSERT_EQ_DBL(play(false), 24 * (2 * 1.5 + 6), 0);

    TEST_CASE();    // A Holographic joker adds its +10 before its own XMult (state_events.lua:893)
    start("HOLO", STAKE_WHITE);
    j = joker(JOKER_TYPE_THE_DUO);
    j->edition = CARD_EDITION_HOLOGRAPHIC;
    pair_of_7s();
    TEST_ASSERT_EQ_DBL(play(false), 24 * (2 + 10) * 2, 0);

    TEST_CASE();    // The Flint halves the level Space Joker just gave (state_events.lua:641-650): 25 x 3 -> 13 x 2
    start("FLINT", STAKE_WHITE);
    g->blind = GAME_BLIND_LARGE + 1;
    g->current_blinds[g->blind] = g_blind_types[GAME_BLIND_FLINT];
    joker(JOKER_TYPE_SPACE_JOKER);
    joker(JOKER_TYPE_OOPS_ALL_6S);
    joker(JOKER_TYPE_OOPS_ALL_6S);      // 4 in 4
    pair_of_7s();
    TEST_ASSERT_EQ_DBL(play(false), (13 + 14) * 2, 0);
}

static int tarots_from_hand(int wealth, bool gold_seal)
{
    start("VAGABOND", STAKE_WHITE);
    joker(JOKER_TYPE_VAGABOND);
    pair_of_7s();
    if (gold_seal) g->hand.cards[0]->seal = CARD_SEAL_GOLD;
    g->wealth = wealth;
    play(false);
    return g->consumables.item_count;
}

static void t_consumable_jokers(void)
{
    TEST_CASE();    // Vagabond: $4 or less when the hand is played (card.lua:3743)
    TEST_ASSERT_EQ_INT(tarots_from_hand(4, false), 1);
    TEST_ASSERT_EQ_INT(tarots_from_hand(5, false), 0);
    TEST_ASSERT_EQ_INT(tarots_from_hand(4, true), 1);       // the Gold Seal's $3 comes too late to count

    for (int seance_first = 0; seance_first < 2; seance_first++)    // one free slot: the leftmost joker fills it
    {
        TEST_CASE();
        start("SLOT", STAKE_WHITE);
        g->consumable_slots = 1;
        joker(seance_first ? JOKER_TYPE_SEANCE : JOKER_TYPE_SUPERPOSITION);
        joker(seance_first ? JOKER_TYPE_SUPERPOSITION : JOKER_TYPE_SEANCE);
        static const int ranks[5] = { CARD_RANK_ACE, CARD_RANK_2, CARD_RANK_3, CARD_RANK_4, CARD_RANK_5 };
        for (int i = 0; i < 5; i++) card(ranks[i], CARD_SUIT_CLUBS, true);
        play(false);
        TEST_ASSERT_EQ_INT(g->consumables.item_count, 1);
        TEST_ASSERT_EQ_INT(g->consumables.items[0].type, seance_first ? ITEM_TYPE_SPECTRAL : ITEM_TYPE_TAROT);
    }

    TEST_CASE();    // 8 Ball: each scored 8 is a 1 in 4 chance of a Tarot (card.lua:3106); certain with two Oops
    start("EIGHT", STAKE_WHITE);
    joker(JOKER_TYPE_8_BALL);
    joker(JOKER_TYPE_OOPS_ALL_6S);
    joker(JOKER_TYPE_OOPS_ALL_6S);
    card(CARD_RANK_8, CARD_SUIT_CLUBS, true);
    card(CARD_RANK_7, CARD_SUIT_CLUBS, true);
    card(CARD_RANK_7, CARD_SUIT_HEARTS, true);
    play(false);
    TEST_ASSERT_EQ_INT(g->consumables.item_count, 0);       // the 8 did not score
    start("EIGHT", STAKE_WHITE);
    joker(JOKER_TYPE_8_BALL);
    joker(JOKER_TYPE_OOPS_ALL_6S);
    joker(JOKER_TYPE_OOPS_ALL_6S);
    card(CARD_RANK_8, CARD_SUIT_CLUBS, true);
    play(false);
    TEST_ASSERT_EQ_INT(g->consumables.item_count, 1);
    TEST_ASSERT_EQ_INT(g->consumables.items[0].type, ITEM_TYPE_TAROT);
}

// ---------- End of round ----------

static void t_end_of_round(void)
{
    TEST_CASE();    // Blue Seal: the Planet of the last hand played (card.lua:1040)
    start("BLUE", STAKE_WHITE);
    card(CARD_RANK_2, CARD_SUIT_CLUBS, false)->seal = CARD_SEAL_BLUE;
    win_with_pair();
    TEST_ASSERT_EQ_INT(g->consumables.item_count, 1);
    TEST_ASSERT_EQ_INT(g->consumables.items[0].type, ITEM_TYPE_PLANET);
    TEST_ASSERT_EQ_INT(g->consumables.items[0].planet.type, game_util_get_planet_type_of_poker_hand(GAME_POKER_HAND_PAIR));

    TEST_CASE();    // To Do List: a new hand at the end of the round only (card.lua:2975)
    start("TODO", STAKE_WHITE);
    joker(JOKER_TYPE_TO_DO_LIST)->param1 = GAME_POKER_HAND_PAIR;
    pair_of_7s();
    play(true);
    TEST_ASSERT_EQ_INT(g->wealth, 24);
    TEST_ASSERT_EQ_INT(g->jokers.jokers[0].param1, GAME_POKER_HAND_PAIR);
    start("TODO", STAKE_WHITE);
    joker(JOKER_TYPE_TO_DO_LIST)->param1 = GAME_POKER_HAND_PAIR;
    win_with_pair();
    TEST_ASSERT(g->jokers.jokers[0].param1 != GAME_POKER_HAND_PAIR);

    TEST_CASE();    // Cloud 9 pays $1 per 9 in the full deck, Satellite $1 per different Planet used (card.lua:1661-1670)
    start("CASH", STAKE_WHITE);
    joker(JOKER_TYPE_CLOUD_9);
    for (int i = 0; i < 3; i++) deck_card(CARD_RANK_9, CARD_SUIT_CLUBS);
    win_with_pair();
    TEST_ASSERT_EQ_INT(g->cash_out_jokers, 3);
    start("CASH", STAKE_WHITE);
    joker(JOKER_TYPE_SATELLITE);
    g->planets_used = 1u << PLANET_TYPE_PLUTO | 1u << PLANET_TYPE_MARS;
    win_with_pair();
    TEST_ASSERT_EQ_INT(g->cash_out_jokers, 2);
}

static void t_stickers(void)
{
    TEST_CASE();    // Rental costs $3, Perishable lasts 5 rounds (game.lua:1914-1915, card.lua:2271-2290)
    start("STICKER", STAKE_GOLD);
    struct Joker *j = joker(JOKER_TYPE_JOKER);
    j->rental = j->perishable = true;
    j->perish_tally = 5;
    for (int round = 1; round <= 5; round++)
    {
        TEST_ASSERT(!j->debuffed);
        int wealth = g->wealth;
        stake_end_of_round_joker(g, 0);
        TEST_ASSERT_EQ_INT(g->wealth, wealth - 3);
        TEST_ASSERT_EQ_INT(j->perish_tally, 5 - round);
    }
    TEST_ASSERT(j->debuffed);

    TEST_CASE();    // Rocket still grows in the round it perishes in: the effect comes first (state_events.lua:98-109)
    start("STICKER", STAKE_GOLD);
    j = joker(JOKER_TYPE_ROCKET);
    j->perishable = true;
    j->perish_tally = 1;
    int before = j->param1;
    g->blind = GAME_BLIND_LARGE + 1;
    win_with_pair();
    TEST_ASSERT_EQ_INT(g->jokers.jokers[0].param1, before + 2);
    TEST_ASSERT(g->jokers.jokers[0].debuffed);

    TEST_CASE();    // Gros Michel goes extinct (1 in 6, certain with three Oops) and still pays its rent
    start("STICKER", STAKE_GOLD);
    joker(JOKER_TYPE_GROS_MICHEL)->rental = true;
    for (int i = 0; i < 3; i++) joker(JOKER_TYPE_OOPS_ALL_6S);
    win_with_pair();
    TEST_ASSERT_EQ_INT(g->jokers.joker_count, 3);
    TEST_ASSERT_EQ_INT(g->wealth, 20 - 3);

    TEST_CASE();    // 1 in 6, not 1 in 4 (game.lua:407)
    int extinct = 0;
    for (int i = 0; i < 300; i++)
    {
        char seed[12];
        snprintf(seed, sizeof(seed), "GM%d", i);
        start(seed, STAKE_WHITE);
        joker(JOKER_TYPE_GROS_MICHEL);
        win_with_pair();
        extinct += g->jokers.joker_count == 0;
    }
    TEST_ASSERT(extinct >= 30 && extinct <= 65);    // 50 expected, 75 at the old odds
}

static void t_sold_joker_ends_the_round(void)
{
    // Selling Luchador against The Wall halves its score; the round then ends with every end-of-round effect
    TEST_CASE();
    start("LUCHADOR", STAKE_WHITE);
    g->blind = GAME_BLIND_LARGE + 1;
    g->current_blinds[g->blind] = g_blind_types[GAME_BLIND_WALL];
    joker(JOKER_TYPE_LUCHADOR);
    joker(JOKER_TYPE_GROS_MICHEL)->rental = true;
    for (int i = 0; i < 3; i++) joker(JOKER_TYPE_OOPS_ALL_6S);
    card(CARD_RANK_2, CARD_SUIT_CLUBS, false)->enhancement = CARD_ENHANCEMENT_GOLD;
    g->score = game_get_current_blind_score() * 0.6;
    g->highlighted_item = 0;
    g->input_focused_zone = INPUT_FOCUSED_ZONE_JOKERS;
    int sell = game_util_get_joker_sell_price(&g->jokers.jokers[0]);
    automated_event_set(AUTOMATED_EVENT_SELL_JOKER, 0);
    run_events(false);
    TEST_ASSERT_EQ_INT(g->jokers.joker_count, 3);           // Luchador sold, Gros Michel extinct
    TEST_ASSERT_EQ_INT(g->wealth, 20 + sell - 3 + 3);       // rent paid, Gold card $3
}

static void t_madness(void)
{
    for (int boss = 0; boss < 2; boss++)    // card.lua:2503: Small and Big Blind only
    {
        TEST_CASE();
        start("MADNESS", STAKE_WHITE);
        joker(JOKER_TYPE_MADNESS);
        joker(JOKER_TYPE_JOKER);
        int before = g->jokers.jokers[0].param1;
        g->blind = boss ? GAME_BLIND_LARGE + 1 : GAME_BLIND_LARGE;
        automated_event_set(AUTOMATED_EVENT_SELECT_BLIND, 0);
        run_events(false);
        TEST_ASSERT_EQ_INT(g->jokers.joker_count, boss ? 2 : 1);
        TEST_ASSERT_EQ_INT(g->jokers.jokers[0].param1, before + (boss ? 0 : 50));
    }
}

static void t_save_fields(void)
{
    TEST_CASE();
    start("SAVE10", STAKE_WHITE);
    g->planets_used = 0x5A5;
    g->seeded = false;
    size_t n = save_serialized_size(g);
    uint8_t *buf = malloc(n);
    TEST_ASSERT(save_serialize(g, buf, n));
    g->planets_used = 0;
    g->seeded = true;
    TEST_ASSERT(save_deserialize(g, buf, n));
    TEST_ASSERT_EQ_INT(g->planets_used, 0x5A5);
    TEST_ASSERT(!g->seeded);
    free(buf);
}

int test_rules_101o(void)
{
    g_test_failures = 0;
    t_gold_seed();
    t_joker_wins();
    t_old_profile();
    t_first_shop_buffoon();
    t_next_ante_rolled_at_cash_out();
    t_ancient_suit();
    t_riff_raff_after_madness();
    t_scoring_jokers();
    t_consumable_jokers();
    t_end_of_round();
    t_stickers();
    t_sold_joker_ends_the_round();
    t_madness();
    t_save_fields();
    return g_test_failures;
}
