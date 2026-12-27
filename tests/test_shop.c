// tests/test_shop.c -- money, prices, rerolls and tags in the shop, on the real engine and the real game_input.c.
// "Oracle" numbers are what the game's own Lua prints for the case of that name in tools/oracle/shop_cases.lua.

#include "tests.h"
#include <stdlib.h>

// host_stubs.c has empty versions for the other suites
#define input_was_button_pressed shop_button_pressed
#define game_input_update        shop_input_update
#include "../src/game_input.c"
#include "../src/core/save.h"

void game_shop_set_singles(void);
extern int g_automated_event_stack_pos;

static unsigned g_pressed;
bool shop_button_pressed(unsigned int button) { return (g_pressed & button) != 0; }
bool input_was_button_released(unsigned int button) { (void)button; return false; }

#define G g_game_state

static void settle(void)
{
    for (int i = 0; g_automated_event_stack_pos >= 0 && i < 100000; i++)
    {
        automated_event_run();
        event_run();
    }
    TEST_ASSERT(g_automated_event_stack_pos < 0);
    for (int i = 0; i < 200; i++) event_run();
}

static void press(unsigned buttons)
{
    g_pressed = buttons;
    shop_input_update(false);
    g_pressed = 0;
    settle();
}

static void new_run(const char *challenge)
{
    memset(&G, 0, sizeof(G));
    event_init();
    automated_event_clear();
    if (challenge == NULL) game_new_run(DECK_RED, STAKE_WHITE, "SHOPCASE");
    for (int i = 0; challenge != NULL && i < CHALLENGE_COUNT; i++)
        if (strcmp(g_challenges[i].id, challenge) == 0) game_new_challenge_run_with_seed(i, "SHOPCASE");
}

static void enter_shop(void)
{
    game_go_to_stage(GAME_STAGE_SHOP, GAME_SUBSTAGE_SHOP_MAIN);
    settle();
}

static void open_shop(const char *challenge)
{
    TEST_CASE();
    new_run(challenge);
    enter_shop();
}

static void give_joker(int type, int edition)
{
    struct Joker j;
    memset(&j, 0, sizeof(j));
    j.type = type;
    j.edition = edition;
    game_add_joker(&j);
}

static void sell_joker(int index)
{
    G.input_focused_zone = INPUT_FOCUSED_ZONE_JOKERS;
    G.highlighted_item = index;
    game_sell_joker();
    settle();
}

// Puts one chosen item in a shop slot and moves the focus there
static struct Item *offer(int slot, enum ItemType type, int subtype)
{
    struct Item *item = &G.shop.items[slot];
    memset(item, 0, sizeof(*item));
    item->available = true;
    item->type = type;
    switch (type)
    {
        case ITEM_TYPE_JOKER:    item->info.joker.type = subtype; game_init_joker(&item->info.joker); break;
        case ITEM_TYPE_PLANET:   item->info.planet.type = subtype; break;
        case ITEM_TYPE_TAROT:    item->info.tarot.type = subtype; break;
        case ITEM_TYPE_SPECTRAL: item->info.spectral.type = subtype; break;
        default: break;
    }
    G.input_focused_zone = INPUT_FOCUSED_ZONE_SHOP_SINGLES;
    G.highlighted_item = slot;
    return item;
}

static int offers(void)
{
    int n = 0;
    for (int i = 0; i < G.shop.total_items; i++) n += G.shop.items[i].available;
    return n;
}

static bool redeem(int slot, int type)
{
    G.shop.vouchers[slot].available = true;
    G.shop.vouchers[slot].type = type;
    if (G.shop.total_vouchers <= slot) G.shop.total_vouchers = slot + 1;
    G.shop.voucher_count++;
    G.highlighted_item = slot;
    bool ok = game_buy_voucher();
    settle();
    return ok;
}

static int next_reroll(void)
{
    game_shop_reroll();
    settle();
    return game_util_get_reroll_cost();
}

// T-S1-067, oracle debt_free_goods: paid goods refused at -$1, free ones and a free reroll allowed
static void t_debt_free_goods(void)
{
    open_shop(NULL);
    struct Item *item = offer(0, ITEM_TYPE_JOKER, JOKER_TYPE_JOKER);
    G.wealth = -1;
    TEST_ASSERT(!game_shop_buy_highlighted_item(false));
    TEST_ASSERT(!game_util_can_buy(1));
    item->free_override = true;
    TEST_ASSERT(game_shop_buy_highlighted_item(false));
    settle();
    TEST_ASSERT_EQ_INT(G.jokers.joker_count, 1);
    TEST_ASSERT_EQ_INT(G.wealth, -1);

    G.highlighted_item = 0;
    G.shop.boosters[0].free_override = true;
    TEST_ASSERT(game_buy_booster());
    settle();
    TEST_ASSERT_EQ_INT(G.wealth, -1);

    TEST_CASE();
    new_run(NULL);
    give_joker(JOKER_TYPE_CHAOS_THE_CLOWN, CARD_EDITION_BASE);
    enter_shop();
    G.wealth = -1;
    game_shop_reroll();
    TEST_ASSERT_EQ_INT(G.stats.times_rerolled, 1);
    game_shop_reroll();                                         // $5 now
    TEST_ASSERT_EQ_INT(G.stats.times_rerolled, 1);
    TEST_ASSERT_EQ_INT(G.wealth, -1);
}

// T-S1-068, oracle credit_card_limit: -20, -40, and -20 once one of the two is debuffed
static void t_credit_cards_stack(void)
{
    open_shop(NULL);
    G.wealth = 0;
    TEST_ASSERT(!game_util_can_buy(1));
    give_joker(JOKER_TYPE_CREDIT_CARD, CARD_EDITION_BASE);
    TEST_ASSERT(game_util_can_buy(20) && !game_util_can_buy(21));
    give_joker(JOKER_TYPE_CREDIT_CARD, CARD_EDITION_BASE);
    TEST_ASSERT(game_util_can_buy(40) && !game_util_can_buy(41));
    G.wealth = -30;
    TEST_ASSERT(redeem(0, VOUCHER_BLANK));                      // $10: exactly -$40
    TEST_ASSERT_EQ_INT(G.wealth, -40);
    G.wealth = 0;
    G.jokers.jokers[0].debuffed = true;
    TEST_ASSERT(game_util_can_buy(20) && !game_util_can_buy(21));
    G.jokers.jokers[1].type = JOKER_TYPE_BLUEPRINT;             // a copier lends nothing (card.lua:593 is the card's own)
    G.jokers.jokers[0].debuffed = false;
    game_reorder_begin(EVENT_CARD_LOCATION_JOKER, 0);
    game_reorder_step(1);
    game_reorder_confirm();
    TEST_ASSERT_EQ_INT(G.jokers.jokers[0].type, JOKER_TYPE_BLUEPRINT);
    TEST_ASSERT(game_util_can_buy(20) && !game_util_can_buy(21));
}

// T-S1-069
static void t_free_rerolls(void)
{
    // oracle chaos_owned: 0 5 6 7
    TEST_CASE();
    new_run(NULL);
    give_joker(JOKER_TYPE_CHAOS_THE_CLOWN, CARD_EDITION_BASE);
    enter_shop();
    G.wealth = 100;
    TEST_ASSERT_EQ_INT(game_util_get_reroll_cost(), 0);
    TEST_ASSERT_EQ_INT(next_reroll(), 5);
    TEST_ASSERT_EQ_INT(next_reroll(), 6);
    TEST_ASSERT_EQ_INT(next_reroll(), 7);
    TEST_ASSERT_EQ_INT(G.wealth, 100 - 5 - 6);

    // oracle chaos_bought_after_paid: 6, then 0 6 7
    open_shop(NULL);
    G.wealth = 100;
    TEST_ASSERT_EQ_INT(next_reroll(), 6);
    offer(0, ITEM_TYPE_JOKER, JOKER_TYPE_CHAOS_THE_CLOWN);
    TEST_ASSERT(game_shop_buy_highlighted_item(false));
    settle();
    TEST_ASSERT_EQ_INT(game_util_get_reroll_cost(), 0);

    // a mid-shop save keeps the counter and the price
    size_t n = save_serialized_size(&G);
    uint8_t *buf = malloc(n);
    G.snapshot_live = true;
    n = save_serialized_size(&G);
    buf = realloc(buf, n);
    TEST_ASSERT(save_serialize(&G, buf, n));
    TEST_ASSERT_EQ_INT(next_reroll(), 6);
    TEST_ASSERT(save_deserialize(&G, buf, n));
    free(buf);
    TEST_ASSERT_EQ_INT(game_util_get_reroll_cost(), 0);
    TEST_ASSERT_EQ_INT(next_reroll(), 6);
    TEST_ASSERT_EQ_INT(next_reroll(), 7);

    // oracle chaos_sold_unused: 0 5
    TEST_CASE();
    new_run(NULL);
    give_joker(JOKER_TYPE_CHAOS_THE_CLOWN, CARD_EDITION_BASE);
    enter_shop();
    sell_joker(0);
    TEST_ASSERT_EQ_INT(game_util_get_reroll_cost(), 5);
}

// T-S1-070, oracle d6_then_surplus: 2, redeem, then 0 3; surplus_then_reroll: 3 4
static void t_surplus_under_d6(void)
{
    TEST_CASE();
    new_run(NULL);
    tag_add(&G, TAG_D6, 0);
    enter_shop();
    G.wealth = 100;
    TEST_ASSERT_EQ_INT(game_util_get_reroll_cost(), 0);
    TEST_ASSERT_EQ_INT(next_reroll(), 1);
    TEST_ASSERT_EQ_INT(next_reroll(), 2);
    TEST_ASSERT(redeem(0, VOUCHER_REROLL_SURPLUS));
    TEST_ASSERT_EQ_INT(game_util_get_reroll_cost(), 0);
    TEST_ASSERT_EQ_INT(next_reroll(), 3);

    open_shop(NULL);
    G.wealth = 100;
    TEST_ASSERT(redeem(0, VOUCHER_REROLL_SURPLUS));
    TEST_ASSERT_EQ_INT(game_util_get_reroll_cost(), 3);
    TEST_ASSERT_EQ_INT(next_reroll(), 4);
}

// T-S1-071: both triggers in one frame are one purchase
static void t_one_press_buys_once(void)
{
    open_shop(NULL);
    offer(0, ITEM_TYPE_PLANET, PLANET_TYPE_PLUTO);
    G.wealth = 10;
    press(INPUT_BUTTON_RIGHT_TRIGGER | INPUT_BUTTON_LEFT_TRIGGER);
    TEST_ASSERT_EQ_INT(G.wealth, 7);
    TEST_ASSERT_EQ_INT(G.consumables.item_count, 1);
    TEST_ASSERT_EQ_INT(G.poker_hand_level[GAME_POKER_HAND_HIGH_CARD], 1);
}

// T-S1-072: button_callbacks.lua:77 hides Buy and Use for a card that is no consumable
static void t_buy_and_use_consumables_only(void)
{
    static const enum ItemType types[] = { ITEM_TYPE_JOKER, ITEM_TYPE_CARD };
    for (int i = 0; i < 2; i++)
    {
        open_shop(NULL);
        offer(0, types[i], 0);
        G.wealth = 10;
        int cards = G.full_deck.card_count;
        press(INPUT_BUTTON_LEFT_TRIGGER);
        TEST_ASSERT_EQ_INT(G.wealth, 10);
        TEST_ASSERT(G.shop.items[0].available);
        TEST_ASSERT_EQ_INT(G.jokers.joker_count, 0);
        TEST_ASSERT_EQ_INT(G.full_deck.card_count, cards);
    }
}

// T-S1-073, oracle buy_and_use_inflation: 1 97. T-S1-074, oracle tag_pack_inflation: 1
static void t_inflation_steps(void)
{
    static const struct { enum ItemType type; int subtype; } goods[] = {
        { ITEM_TYPE_PLANET, PLANET_TYPE_PLUTO }, { ITEM_TYPE_TAROT, TAROT_TYPE_HERMIT }, { ITEM_TYPE_SPECTRAL, SPECTRAL_TYPE_BLACK_HOLE },
    };
    for (int i = 0; i < 3; i++)
    {
        open_shop("c_inflation_1");
        offer(0, goods[i].type, goods[i].subtype);
        G.wealth = 100;
        int price = game_util_get_shop_item_buy_price(0);
        TEST_ASSERT(game_shop_buy_highlighted_item(true));
        TEST_ASSERT_EQ_INT(G.wealth, 100 - price);
        TEST_ASSERT_EQ_INT(G.inflation, 1);
        settle();
    }

    TEST_CASE();
    new_run("c_inflation_1");
    G.blind_tags[0].type = TAG_CHARM;
    TEST_ASSERT(game_skip_blind());
    settle();
    TEST_ASSERT(G.in_tag_pack);
    TEST_ASSERT_EQ_INT(G.inflation, 1);
}

// T-S1-075, oracle inflation_129: 129 131
static void t_inflation_no_ceiling(void)
{
    open_shop("c_inflation_1");
    for (int i = 0; i < 129; i++) shop_inflate(&G);
    TEST_ASSERT_EQ_INT(G.inflation, 129);
    TEST_ASSERT_EQ_INT(shop_joker_buy_price(2, CARD_EDITION_BASE, 0), 131);
    size_t n = save_serialized_size(&G);
    uint8_t *buf = malloc(n);
    TEST_ASSERT(save_serialize(&G, buf, n));
    G.inflation = 0;
    TEST_ASSERT(save_deserialize(&G, buf, n));
    TEST_ASSERT_EQ_INT(G.inflation, 129);
    free(buf);
}

// T-S1-076, oracle consumable_sell: Tarot, Spectral, Planet, Negative Tarot, Negative Planet
static void expect_sell(int tarot, int spectral, int planet, int neg_tarot, int neg_planet)
{
    struct Tarot t = { .type = TAROT_TYPE_FOOL }, nt = { .type = TAROT_TYPE_FOOL, .edition = CARD_EDITION_NEGATIVE };
    struct Planet p = { .type = PLANET_TYPE_PLUTO }, np = { .type = PLANET_TYPE_PLUTO, .edition = CARD_EDITION_NEGATIVE };
    struct Spectral s = { .type = SPECTRAL_TYPE_GRIM };
    TEST_CASE();
    TEST_ASSERT_EQ_INT(game_util_get_tarot_sell_price(&t), tarot);
    TEST_ASSERT_EQ_INT(game_util_get_spectral_sell_price(&s), spectral);
    TEST_ASSERT_EQ_INT(game_util_get_planet_sell_price(&p), planet);
    TEST_ASSERT_EQ_INT(game_util_get_tarot_sell_price(&nt), neg_tarot);
    TEST_ASSERT_EQ_INT(game_util_get_planet_sell_price(&np), neg_planet);
    t.sell_bonus = 3;       // Gift Card comes on top
    TEST_ASSERT_EQ_INT(game_util_get_tarot_sell_price(&t), tarot + 3);
}

static void t_consumable_sell_price(void)
{
    new_run("c_inflation_1");
    expect_sell(1, 2, 1, 4, 4);
    G.vouchers_owned[VOUCHER_CLEARANCE_SALE] = true;
    expect_sell(1, 1, 1, 3, 3);
    G.vouchers_owned[VOUCHER_LIQUIDATION] = true;
    expect_sell(1, 1, 1, 2, 2);
    G.vouchers_owned[VOUCHER_CLEARANCE_SALE] = G.vouchers_owned[VOUCHER_LIQUIDATION] = false;
    shop_inflate(&G);
    expect_sell(2, 2, 2, 4, 4);
    G.inflation = 0;
    shop_set_inflation(0);
    give_joker(JOKER_TYPE_ASTRONOMER, CARD_EDITION_BASE);
    expect_sell(1, 2, 1, 4, 1);
}

// T-S1-077, oracle negative_space: 2 held, limit 0 1 2 -> no no yes. A pack takes a Negative at any count.
static void t_negative_needs_room(void)
{
    for (int limit = 0; limit <= 2; limit++)
    {
        open_shop(NULL);
        give_joker(JOKER_TYPE_JOKER, CARD_EDITION_BASE);
        give_joker(JOKER_TYPE_JOKER, CARD_EDITION_BASE);
        G.joker_slots = limit;
        offer(0, ITEM_TYPE_JOKER, JOKER_TYPE_JOKER)->info.joker.edition = CARD_EDITION_NEGATIVE;
        G.wealth = 100;
        TEST_ASSERT_EQ_INT(game_shop_buy_highlighted_item(false), limit == 2);
        settle();
        TEST_ASSERT_EQ_INT(G.wealth, limit == 2 ? 93 : 100);    // $2 + $5
    }
    TEST_CASE();
    G.joker_slots = 0;
    G.shop.booster_items[0] = G.shop.items[0];
    G.shop.booster_items[0].type = ITEM_TYPE_JOKER;
    G.shop.booster_items[0].info.joker.edition = CARD_EDITION_NEGATIVE;
    G.shop.booster_items[0].available = true;
    G.highlighted_item = 0;
    TEST_ASSERT(game_use_booster_item());
    automated_event_clear();
}

// T-S1-078, oracle overstock_after_buy: 3 true (the unsold card is now the first)
static void t_overstock_fills_the_row(void)
{
    open_shop(NULL);
    G.wealth = 100;
    offer(0, ITEM_TYPE_PLANET, PLANET_TYPE_PLUTO);
    TEST_ASSERT(game_shop_buy_highlighted_item(true));
    settle();
    TEST_ASSERT_EQ_INT(offers(), 1);
    struct Item kept = G.shop.items[1];
    int kept_id = g_seedrun.shop_sort_id[1];
    TEST_ASSERT(redeem(0, VOUCHER_OVERSTOCK));
    TEST_ASSERT_EQ_INT(offers(), 3);
    TEST_ASSERT_EQ_INT(G.shop.item_count, 3);
    TEST_ASSERT_EQ_INT(seedrun_item_card(&G.shop.items[0]).center, seedrun_item_card(&kept).center);
    TEST_ASSERT_EQ_INT(g_seedrun.shop_sort_id[0], kept_id);
}

// T-S1-079, oracle tag_voucher_clears_main: 2 offers, then none for the next shop
static void t_any_voucher_clears_the_offer(void)
{
    TEST_CASE();
    new_run(NULL);
    tag_add(&G, TAG_VOUCHER, 0);
    enter_shop();
    G.wealth = 100;
    TEST_ASSERT_EQ_INT(G.shop.voucher_count, 2);
    TEST_ASSERT_EQ_INT(G.shop.vouchers[0].type, G.current_ante_voucher);
    G.highlighted_item = 1;
    TEST_ASSERT(game_buy_voucher());
    TEST_ASSERT(G.shop.vouchers[0].available);                  // still on sale here
    TEST_ASSERT_EQ_INT(G.current_ante_voucher, -1);
}

// T-S1-080, oracle glyph_floor: 0 -1 stored, 1 hand and 0 discards in play
static void t_glyphs_have_no_floor(void)
{
    open_shop(NULL);
    G.total_hands = 1;
    G.total_discards = 0;
    voucher_redeem(&G, VOUCHER_HIEROGLYPH);
    voucher_redeem(&G, VOUCHER_PETROGLYPH);
    TEST_ASSERT_EQ_INT(G.total_hands, 0);
    TEST_ASSERT_EQ_INT(G.total_discards, -1);
    TEST_ASSERT_EQ_INT(game_util_get_hands(), 1);
    TEST_ASSERT_EQ_INT(game_util_get_discards(), 0);
    // Burglar's +3 is added on top of this by the blind-select Joker loop (card.lua:2522), covered in test_s1a
}

// T-S1-081, oracle boss_tag: true 100
static void t_boss_tag_uses_the_reroll(void)
{
    TEST_CASE();
    new_run(NULL);
    G.wealth = 100;
    G.vouchers_owned[VOUCHER_DIRECTORS_CUT] = true;
    G.blind_tags[0].type = TAG_BOSS;
    TEST_ASSERT(game_skip_blind());
    settle();
    TEST_ASSERT(!game_reroll_boss_blind());
    TEST_ASSERT_EQ_INT(G.wealth, 100);
}

// T-S1-082, oracle rare_tag_exhausted: no free offer with every Rare held, one with a Rare left; the tag is gone either way
static void t_rare_tag_exhausted(void)
{
    for (int missing = 0; missing < 2; missing++)
    {
        TEST_CASE();
        new_run(NULL);
        G.joker_slots = 99;
        int skip = missing;
        for (int type = 0; type < JOKER_TYPE_COUNT; type++)
            if (g_joker_types[type].rarity == JOKER_RARITY_RARE && skip-- <= 0) give_joker(type, CARD_EDITION_BASE);
        tag_add(&G, TAG_RARE, 0);
        enter_shop();
        int free_offers = 0;
        for (int i = 0; i < G.shop.total_items; i++) free_offers += G.shop.items[i].available && G.shop.items[i].free_override;
        TEST_ASSERT_EQ_INT(free_offers, missing);
        TEST_ASSERT_EQ_INT(G.active_tag_count, 0);
    }
}

// T-S1-083, oracle double_tags: 39 Doubles and an Investment give 40
static void t_forty_tags(void)
{
    TEST_CASE();
    new_run(NULL);
    for (int i = 0; i < 39; i++) tag_add(&G, TAG_DOUBLE, 0);
    TEST_ASSERT_EQ_INT(G.active_tag_count, 39);
    tag_add(&G, TAG_INVESTMENT, 0);
    TEST_ASSERT_EQ_INT(G.active_tag_count, 40);
    size_t n = save_serialized_size(&G);
    uint8_t *buf = malloc(n);
    TEST_ASSERT(save_serialize(&G, buf, n) && save_deserialize(&G, buf, n));
    free(buf);
    TEST_ASSERT_EQ_INT(G.active_tag_count, 40);
    TEST_ASSERT_EQ_INT(tag_on_boss_defeat_cashout(&G, true), 1000);

    TEST_CASE();
    for (int i = 0; i < 39; i++) tag_add(&G, TAG_DOUBLE, 0);
    tag_add(&G, TAG_CHARM, 0);
    tag_resolve_immediate(&G, g_blind_types, NULL);
    TEST_ASSERT_EQ_INT(G.pending_tag_pack_count, 40);
    n = save_serialized_size(&G);
    buf = malloc(n);
    TEST_ASSERT(save_serialize(&G, buf, n) && save_deserialize(&G, buf, n));
    free(buf);
    TEST_ASSERT_EQ_INT(G.pending_tag_pack_count, 40);
}

int test_shop(void)
{
    g_test_failures = 0;
    t_debt_free_goods();
    t_credit_cards_stack();
    t_free_rerolls();
    t_surplus_under_d6();
    t_one_press_buys_once();
    t_buy_and_use_consumables_only();
    t_inflation_steps();
    t_inflation_no_ceiling();
    t_consumable_sell_price();
    t_negative_needs_room();
    t_overstock_fills_the_row();
    t_any_voucher_clears_the_offer();
    t_glyphs_have_no_floor();
    t_boss_tag_uses_the_reroll();
    t_rare_tag_exhausted();
    t_forty_tags();
    shop_set_inflation(0);
    automated_event_clear();
    event_init();
    return g_test_failures;
}
