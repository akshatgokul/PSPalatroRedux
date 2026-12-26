// tests/test_seedparity.c — plays the scenario of every golden file (tests/parity/golden, written by the real
// game's Lua code) through the real run flow of game.c and compares the port's state after each event.
// The JSON reader and the comparisons come from the pools replay harness: mirror() copies the port's state
// into its BalaState `g_st`, so they check the game and not balapool.

#define main pools_replay_main
#include "parity/pools/replay.c"
#undef main
#define main pools_limits_main
#include "parity/pools/limits.c"
#undef main

#include <dirent.h>
#include "global.h"
#include "core/blinds.h"
#define main rolls_pools_main
#include "parity/rolls/pools.c"
#undef main
#include "tests.h"

extern int g_automated_event_stack_pos;
extern bool g_host_skip_run_saves;     // host_stubs.c

#define GOLDEN_DIR "parity/golden/"

// `path` in the tests folder, wherever the program is started
static const char *in_tests(const char *path)
{
    static char full[600];
    const char *slash = strrchr(__FILE__, '/'), *back = strrchr(__FILE__, '\\');
    if (back > slash) slash = back;
    snprintf(full, sizeof(full), "%.*s%s", slash ? (int)(slash + 1 - __FILE__) : 0, __FILE__, path);
    return full;
}

static struct GameState *const g = &g_game_state;

static void settle(void)
{
    for (int i = 0; g_automated_event_stack_pos >= 0; i++)
    {
        if (i > 100000) { fail("events never end"); return; }
        automated_event_run();
        event_run();
    }
}

static void mirror(void)
{
    static struct CardReferences deck;
    g_st = *seedrun_state(g);
    g_st.boss = seedrun_boss_id(g->current_blinds[2].type);
    g_st.voucher = seedrun_voucher_center(g->current_ante_voucher);
    g_st.tag_small = seedrun_tag_id(g->blind_tags[0].type);
    g_st.tag_big = seedrun_tag_id(g->blind_tags[1].type);

    // Read back from the jokers that use them
    struct Joker idol = { .type = JOKER_TYPE_THE_IDOL }, mail = { .type = JOKER_TYPE_MAIL_IN_REBATE },
                 castle = { .type = JOKER_TYPE_CASTLE }, ancient = { .type = JOKER_TYPE_ANCIENT_JOKER };
    game_init_joker(&idol);
    game_init_joker(&mail);
    game_init_joker(&castle);
    game_init_joker(&ancient);
    struct Card target = { .rank = idol.param1 / 4, .suit = idol.param1 % 4 };
    g_st.idol_front = seedrun_card_front(&target);
    target = (struct Card){ .rank = mail.param1 };
    g_st.mail_front = seedrun_card_front(&target);
    target = (struct Card){ .suit = castle.param2 };
    g_st.castle_front = seedrun_card_front(&target);
    target = (struct Card){ .suit = ancient.param1 };
    g_st.ancient_suit = bala_cards[seedrun_card_front(&target)][0];

    game_util_shuffle_deck(&deck);
    g_st.deck_count = deck.card_count;
    for (int i = 0; i < deck.card_count; i++)
        for (int k = 0; k < g->full_deck.card_count; k++)
            if (g->full_deck.cards[k] == deck.cards[i]) g_st.deck[i] = k;
}

static void check_port_hand(const Json *ev)
{
    mirror();
    g_st.deck_count = g->hand.card_count;
    for (int i = 0; i < g->hand.card_count; i++)
        for (int k = 0; k < g->full_deck.card_count; k++)
            if (g->full_deck.cards[k] == g->hand.cards[i]) g_st.deck[i] = k;
    check_hand(str(ev, "hand"), g->hand.card_count);
}

// Items from `first_new` on were drawn by this event: their To Do List hands are checked too.
static void check_items(const char *what, const Json *want, const struct Item *items, int n, int first_new)
{
    BalaCard cards[MAX_ITEM_TYPES];
    int count = 0;
    for (int i = 0; i < n; i++)
    {
        if (!items[i].available) continue;
        cards[count] = seedrun_item_card(&items[i]);
        cards[count++].sort_id = i >= first_new ? INT32_MAX : 0;
    }
    check_cards(what, want, cards, count);
}

static void check_new_jokers(int first)
{
    for (int i = first; i < g->jokers.joker_count; i++)
    {
        struct Item item = { .type = ITEM_TYPE_JOKER, .info.joker = g->jokers.jokers[i] };
        BalaCard card = seedrun_item_card(&item);
        card.sort_id = INT32_MAX;
        check_to_do(&card);
    }
}

// The golden file has three rolls per ante; the port keeps those of the Small and Big Blind.
static void check_orbital(void)
{
    if (g_orbital.count == 0) return;
    int slot = (g->ante + g_seedrun.ante_offset) % SEEDRUN_ORBITAL_SLOTS;
    for (int i = 0; i < 2; i++) check_hand_roll("orbital hand", &g_orbital, seedrun_hand_id(g_seedrun.orbital[slot].hand[i]));
    g_orbital.used++;
}

// Hallucination and Riff-Raff belong to the joker rolls. They are done here with the game's keys, so this
// test only depends on the run flow: a debuffed Hallucination keeps the port's own roll quiet.
static int s_hallucinations;

static void hide_hallucinations(void)
{
    char key[32];
    snprintf(key, sizeof(key), "halu%d", g->ante + g_seedrun.ante_offset);
    s_hallucinations = 0;
    for (int i = 0; i < g->jokers.joker_count; i++)
    {
        if (g->jokers.jokers[i].type != JOKER_TYPE_HALLUCINATION) continue;
        g->jokers.jokers[i].debuffed = true;
        if (g->consumables.item_count + s_hallucinations < g->consumable_slots && pseudorandom(key) < 0.5) s_hallucinations++;
    }
}

static void add_hallucinated_tarots(void)
{
    for (; s_hallucinations > 0; s_hallucinations--)
    {
        struct Item item;
        seedrun_create_item(g, BTYPE_TAROT, false, BALA_NIL, false, BC_NONE, "hal", &item);
        g->consumables.items[g->consumables.item_count++] = (struct ConsumableItem){ .type = ITEM_TYPE_TAROT, .tarot = item.info.tarot };
    }
}

static void riff_raff(void)
{
    int first = g->jokers.joker_count;
    for (int i = 0; i < first; i++)
    {
        if (g->jokers.jokers[i].type != JOKER_TYPE_RIFF_RAFF) continue;
        for (int k = 0; k < 2 && game_util_has_room_in_jokers(); k++)
        {
            struct Item item;
            seedrun_create_item(g, BTYPE_JOKER, false, 0, false, BC_NONE, "rif", &item);
            game_add_joker(&item.info.joker);
        }
    }
    check_new_jokers(first);
}

static bool pack_is_open(void)
{
    return g->stage == GAME_STAGE_SHOP &&
           (g->sub_stage == GAME_SUBSTAGE_SHOP_BOOSTER_HAND || g->sub_stage == GAME_SUBSTAGE_SHOP_BOOSTER_NO_HAND);
}

static void check_open_pack(const Json *ev)
{
    if (!pack_is_open()) { fail("the port opened no pack"); return; }
    check_items("pack card", get(ev, "contents"), g->shop.booster_items, g->shop.booster_total_items, 0);
    if (get(ev, "hand")) check_port_hand(ev);
    add_hallucinated_tarots();
}

// Leaves the open pack or starts the skip; either may open the next tag pack.
static void advance_skip(void)
{
    hide_hallucinations();
    if (g_skipping) game_finish_booster_pack();
    else
    {
        int first = g->jokers.joker_count;
        if (!game_skip_blind()) fail("the port cannot skip this blind");
        check_new_jokers(first);
    }
    settle();
}

static void port_run_start(const Json *ev)
{
    int deck = 0;
    while (deck < DECK_TYPE_COUNT && strcmp(bala_centers[seedrun_deck_center(deck)].key, str(ev, "deck")) != 0) deck++;
    if (deck == DECK_TYPE_COUNT) { fail("unknown deck %s", str(ev, "deck")); return; }
    g_skipping = false;
    game_new_run(deck, num(ev, "stake") - 1, str(ev, "seed"));
    mirror();

    const char *p = str(ev, "cards");
    int i = 0;
    for (; *p; p += 3, p += *p == ' ', i++)
        if (i >= g_st.card_count || strncmp(p, bala_cards[g_st.cards[i].front], 3) != 0) { fail("deck card %d", i); return; }
    if (i != g_st.card_count) fail("deck size: golden %d, port %d", i, g_st.card_count);

    int16_t held[MAX_CONSUMABLES];
    for (int k = 0; k < g->consumables.item_count; k++)
    {
        const struct ConsumableItem *item = &g->consumables.items[k];
        held[k] = seedrun_item_center(item->type, item->type == ITEM_TYPE_TAROT ? item->tarot.type : item->spectral.type);
    }
    check_centers("consumable", get(ev, "consumables"), held, g->consumables.item_count);

    const struct { const char *key; double val; } rates[] =
    {
        { "joker", g_st.joker_rate }, { "tarot", g_st.tarot_rate }, { "planet", g_st.planet_rate },
        { "spectral", g_st.spectral_rate }, { "playing_card", g_st.playing_card_rate }, { "edition", g_st.edition_rate },
    };
    for (int k = 0; k < 6; k++)
        if (!get(get(ev, "rates"), rates[k].key) || get(get(ev, "rates"), rates[k].key)->num != rates[k].val) fail("%s rate", rates[k].key);
    check_info(ev);
    check_shuffle(ev);
    check_orbital();
}

static void port_round_end(const Json *ev)
{
    int hand = GAME_POKER_HAND_HIGH_CARD;
    while (hand < GAME_POKER_HAND_COUNT && strcmp(bala_hand_names[seedrun_hand_id(hand)], str(ev, "hand")) != 0) hand++;
    if (hand == GAME_POKER_HAND_COUNT) { fail("unknown hand '%s'", str(ev, "hand")); return; }

    // What the scoring event does for the hand that beats the blind
    game_increment_played_poker_hand(hand);
    if (hand == GAME_POKER_HAND_FIVE_OF_A_KIND) g->five_of_a_kind_enabled = true;
    if (hand == GAME_POKER_HAND_FLUSH_FIVE) g->flush_five_enabled = true;
    if (hand == GAME_POKER_HAND_FLUSH_HOUSE) g->flush_house_enabled = true;
    if (g->blind > GAME_BLIND_LARGE) deck_on_boss_defeat(g);
    tag_on_round_end(g);
    blind_on_defeat(g);
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_WON);
    mirror();
    check_info(ev);
}

static void port_shop(const Json *ev)
{
    int16_t vouchers[MAX_SHOP_VOUCHERS], packs[MAX_BOOSTERS];
    int voucher_count = 0;
    game_go_to_stage(GAME_STAGE_SHOP, GAME_SUBSTAGE_SHOP_MAIN);
    check_items("shop slot", get(ev, "jokers"), g->shop.items, g->shop.total_items, 0);
    for (int i = 0; i < g->shop.total_vouchers; i++)
        if (g->shop.vouchers[i].available) vouchers[voucher_count++] = seedrun_voucher_center(g->shop.vouchers[i].type);
    check_centers("voucher", get(ev, "vouchers"), vouchers, voucher_count);
    for (int i = 0; i < g->shop.total_boosters; i++)
    {
        const struct BoosterPack *pack = &g->shop.boosters[i].booster;
        packs[i] = seedrun_pack_center(pack->type, pack->size, pack->image);
    }
    check_centers("booster", get(ev, "boosters"), packs, g->shop.total_boosters);
    mirror();
    check_shuffle(ev);
}

// The extra moves of parity/pools/states.lua (plans double, vouchers and endless).
static bool s_plan;

static void port_op(const Json *ev)
{
    const char *op = str(ev, "op"), *arg = str(ev, "arg");
    int slots = g->shop.total_items;
    g->highlighted_item = num(ev, "arg") - 1;
    if (strcmp(op, "close") == 0)
    {
        if (pack_is_open()) game_finish_booster_pack();
    }
    else if (strcmp(op, "tag") == 0)
    {
        int tag = 0;
        while (tag < TAG_TYPE_COUNT && strcmp(bala_tags[seedrun_tag_id(tag)].key, arg) != 0) tag++;
        if (tag == TAG_TYPE_COUNT) fail("unknown tag %s", arg);
        else tag_add(g, tag, GAME_POKER_HAND_NONE);
    }
    else if (strcmp(op, "redeem") == 0)
    {
        for (int i = 0; i < g->shop.total_vouchers; i++)
            if (g->shop.vouchers[i].available && seedrun_voucher_center(g->shop.vouchers[i].type) == find_center(arg)) g->highlighted_item = i;
        if (g->highlighted_item < 0 || !game_buy_voucher()) fail("cannot redeem %s", arg);
    }
    else if (strcmp(op, "buy") == 0)
    {
        if (!game_shop_buy_highlighted_item(false)) fail("cannot buy slot %d", num(ev, "arg"));
    }
    else if (strcmp(op, "pick") == 0)
    {
        if (!game_use_booster_item()) fail("cannot pick card %d", num(ev, "arg"));
    }
    else fail("unknown op '%s'", op);
    settle();
    if (get(ev, "jokers")) check_items("shop slot", get(ev, "jokers"), g->shop.items, g->shop.total_items, slots);
}

static void port_event(const Json *ev)
{
    g->wealth = 10000;
    const char *name = str(ev, "ev");
    if (strcmp(name, "run_start") == 0)
    {
        s_plan = strcmp(str(ev, "variant"), "base") != 0 && strcmp(str(ev, "variant"), "skip") != 0;
        port_run_start(ev);
    }
    else if (strcmp(name, "op") == 0) port_op(ev);
    else if (strcmp(name, "tag_pack") == 0)
    {
        advance_skip();
        g_skipping = true;
        check_open_pack(ev);
    }
    else if (strcmp(name, "blind_skip") == 0)
    {
        advance_skip();
        g_skipping = false;
        if (pack_is_open()) fail("the port opened one more pack");
        mirror();
        check_info(ev);
    }
    else if (strcmp(name, "round_start") == 0)
    {
        riff_raff();
        game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);
        mirror();
        check_shuffle(ev);
        settle();
        check_port_hand(ev);
        int boss = seedrun_boss_id(g->current_blinds[g->blind].type);
        expect_str("blind", str(ev, "blind"), g->blind == GAME_BLIND_SMALL ? "bl_small" : g->blind == GAME_BLIND_LARGE ? "bl_big" :
                   bala_bosses[boss].key);
    }
    else if (strcmp(name, "round_end") == 0) port_round_end(ev);
    else if (strcmp(name, "shop") == 0) port_shop(ev);
    else if (strcmp(name, "reroll") == 0)
    {
        game_shop_reroll();
        check_items("shop slot", get(ev, "jokers"), g->shop.items, g->shop.total_items, 0);
    }
    else if (strcmp(name, "pack") == 0)
    {
        g->highlighted_item = num(ev, "slot") - 1;
        hide_hallucinations();
        if (!game_buy_booster()) fail("cannot buy the pack");
        settle();
        check_open_pack(ev);
        if (s_plan) return;     // an op closes it
        game_finish_booster_pack();
        settle();
    }
    else if (strcmp(name, "blind_select") == 0)
    {
        game_go_to_stage(GAME_STAGE_BLINDS, GAME_SUBSTAGE_BLINDS_DEFAULT);
        mirror();
        check_info(ev);
        check_orbital();
    }
    else fail("unknown event '%s'", name);
}

// Plays `text`; the first difference is left in g_error.
static void play_golden(char *text, const char *name)
{
    int last_ante = 8;
    bool finished = false;
    g_error[0] = '\0';
    find_hands(name);
    for (int line = 1; *text && !g_error[0]; line++)
    {
        char *eol = text + strcspn(text, "\n");
        char *next = *eol ? eol + 1 : eol;
        *eol = '\0';
        g_text = text;
        g_node_count = 0;
        Json *ev = parse_value();
        if (get(ev, "last_ante")) last_ante = num(ev, "last_ante");
        snprintf(g_where, sizeof(g_where), "line %d %s ante %d", line, str(ev, "ev"), num(ev, "ante"));
        queue_hands(ev);
        g_event_sort_id = 0;
        port_event(ev);
        if (g_orbital.used != g_orbital.count || g_to_do.used != g_to_do.count) fail("a hand roll was not checked");
        if (seedrun_overflowed() || pr_overflowed()) fail("overflow flag set");
        finished = strcmp(str(ev, "ev"), "round_end") == 0 && num(ev, "ante") == last_ante + 1;
        text = next;
    }
    if (!finished) fail("file stops before the boss of ante %d is beaten", last_ante);
}

// The comparison must be able to fail: one changed card, tag or seed is found.
static void t_notices_changes(void)
{
    static const struct { const char *find; char change; } CASES[] =
    {
        { "\"seed\":\"", '9' }, { "\"key\":\"j_", 'x' }, { "\"tag_big\":\"tag_", 'x' }, { "\"idol\":\"", 'x' }, { "\"hand\":\"", 'x' },
    };
    const char *name = "11111111_b_red_s1.jsonl";
    TEST_CASE();
    for (int i = 0; i < (int)(sizeof(CASES) / sizeof(CASES[0])); i++)
    {
        char *text = read_file(in_tests(GOLDEN_DIR "11111111_b_red_s1.jsonl"));
        char *at = text ? strstr(text, CASES[i].find) : NULL;
        TEST_ASSERT(at != NULL);
        if (at == NULL) { free(text); continue; }
        at[strlen(CASES[i].find)] = CASES[i].change;
        play_golden(text, name);
        TEST_ASSERT(g_error[0] != '\0');
        free(text);
    }
}

static void play_file(const char *dir, const char *name)
{
    char path[300];
    snprintf(path, sizeof(path), "%s%s", dir, name);
    char *text = read_file(in_tests(path));
    if (text != NULL) play_golden(text, name);
    else strcpy(g_error, "cannot open");
    free(text);
    if (g_error[0] != '\0') printf("FAIL %s: %s\n", name, g_error);
    TEST_ASSERT(g_error[0] == '\0');
}

// Bought cards and vouchers, piles of tags, and an endless run to ante 42. The *_states files are left out:
// they ban and lock cards in ways the port cannot, t_balapool replays those.
static void t_purchases(void)
{
    TEST_CASE();
    play_file("parity/pools/golden/", "ABCD1234_b_red_s1_double.jsonl");
    play_file("parity/pools/golden/", "ABCD1234_b_red_s1_endless.jsonl");
    play_file("parity/pools/golden/", "ABCD1234_b_red_s1_vouchers.jsonl");
}

// What the port itself cannot reach: every branch of core/balapool on its own, and its limits (as pools/run.sh)
static void t_balapool(void)
{
    static const char *const names[] = { "7LB2WVPK_b_zodiac_s4", "ABCD1234_b_red_s1", "K9QF7M3X_b_abandoned_s8", "PSPARITY_b_checkered_s5",
        "TESTSEED_b_erratic_s8", "UV6E2YRB_b_magic_s4", "ZZZZZZZZ_b_ghost_s1" };
    TEST_CASE();
    g_trace = tmpfile();
    TEST_ASSERT(g_trace != NULL);
    if (g_trace == NULL) return;
    bala_set_trace(g_trace);
    for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
    {
        char path[120];
        snprintf(path, sizeof(path), "parity/pools/golden/%s_states.jsonl", names[i]);
        TEST_ASSERT(replay_file(in_tests(path)));
    }
    bala_set_trace(NULL);
    fclose(g_trace);
    TEST_ASSERT_EQ_INT(pools_limits_main(), 0);
    game_new_run(DECK_RED, STAKE_WHITE, "POOLS");
    TEST_ASSERT_EQ_INT(rolls_pools_main(), 0);      // core/jokers.c draws like core/balapool.c
}

static void t_golden_files(void)
{
    int files = 0, passed = 0;
    TEST_CASE();
    DIR *dir = opendir(in_tests(GOLDEN_DIR));
    TEST_ASSERT(dir != NULL);
    if (dir == NULL) return;
    for (struct dirent *entry; (entry = readdir(dir)) != NULL;)
    {
        if (strstr(entry->d_name, "_b_") == NULL) continue;     // the golden files are SEED_b_DECK_sSTAKE.jsonl
        play_file(GOLDEN_DIR, entry->d_name);
        files++;
        if (g_error[0] == '\0') passed++;
    }
    closedir(dir);
    printf("seedparity: %d of %d golden files PASS\n", passed, files);
    TEST_ASSERT_EQ_INT(files, 270);
}

int test_seedparity(void)
{
    int before = g_test_failures;
    struct Settings saved = g_settings;
    memset(&g_settings, 0, sizeof(g_settings));
    g_settings.hand_size = 8;
    g_settings.hands = 4;
    g_settings.discards = 3;
    g_settings.wealth = 4;
    g_settings.joker_slots = 5;
    g_settings.consumable_slots = 2;
    g_settings.shop_item_slots = 2;
    g_settings.shop_booster_slots = 2;
    g_settings.ante_score_scaling = 1;

    g_host_skip_run_saves = true;
    FILE *hands = fopen(in_tests("parity/pools/hands.tsv"), "rb");
    TEST_ASSERT(hands != NULL);
    if (hands != NULL)
    {
        (void)!fread(g_hands_text, 1, sizeof(g_hands_text) - 1, hands);
        fclose(hands);
        if (setjmp(g_bad_json) == 0)
        {
            t_golden_files();
            t_purchases();
            t_balapool();
            t_notices_changes();
        }
        else TEST_ASSERT(!"bad JSON in a golden file");
    }
    game_set_run_active(false);
    g_host_skip_run_saves = false;
    g_settings = saved;
    return g_test_failures - before;
}
