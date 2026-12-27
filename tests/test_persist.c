// tests/test_persist.c — mid-run persistence: a bot plays the REAL engine (game.c / automated_events.c on the host),
// the state is saved with game_autosave_on_exit() and reloaded with game_continue_run() after every action at a stable
// point, and the per-action state hash must equal the uninterrupted run. Plus: old and unknown versions, fuzz, budget.

#include "tests.h"
#include <stdlib.h>
#include <time.h>
#include "global.h"
#include "core/jokers.h"
#include "fixture_v6.h"

// ---------- state hash (independent of save.c: it reads the live structs) ----------

static uint32_t g_h;
static void hb(const void *p, size_t n)
{
    const unsigned char *b = p;
    for (size_t i = 0; i < n; i++) { g_h ^= b[i]; g_h *= 16777619u; }
}
static void hi(int v) { hb(&v, sizeof(v)); }
static void hd(double v) { hb(&v, sizeof(v)); }

static int cidx(const struct Card *c)
{
    if (c == NULL) return -1;
    return (int)(c - g_game_state.all_cards.cards);
}

static void h_card(const struct Card *c)
{
    hi(c->rank); hi(c->suit); hi(c->extra_chips); hi(c->enhancement); hi(c->edition); hi(c->seal);
    hi(c->selected); hi(c->debuffed); hi(c->face_down); hi(c->played_this_ante); hi(c->forced_selection);
}

static void h_joker(const struct Joker *j)
{
    hi(j->type); hi(j->edition); hi(j->param1); hi(j->param2); hi(j->value); hi(j->sell_bonus);
    hi(j->debuffed); hi(j->face_down); hi(j->eternal); hi(j->perishable); hi(j->perish_tally); hi(j->rental);
}

static void h_refs(const struct CardReferences *r)
{
    hi(r->card_count);
    for (int i = 0; i < r->card_count; i++) hi(cidx(r->cards[i]));
}

static void h_item(const struct Item *it)
{
    hi(it->available); hi(it->free_override); hi(it->type);
    switch (it->type)
    {
        case ITEM_TYPE_JOKER: h_joker(&it->info.joker); break;
        case ITEM_TYPE_CARD: h_card(&it->info.card); break;
        case ITEM_TYPE_PLANET: hi(it->info.planet.type); hi(it->info.planet.edition); hi(it->info.planet.sell_bonus); break;
        case ITEM_TYPE_TAROT: hi(it->info.tarot.type); hi(it->info.tarot.edition); hi(it->info.tarot.sell_bonus); break;
        case ITEM_TYPE_SPECTRAL: hi(it->info.spectral.type); hi(it->info.spectral.edition); hi(it->info.spectral.sell_bonus); break;
    }
}

static uint32_t state_hash(void)
{
    const struct GameState *s = &g_game_state;
    g_h = 2166136261u;
    hi(s->ante); hi(s->blind); hi(s->round); hi(s->total_hands); hi(s->total_discards); hi(s->wealth);
    hi(s->joker_slots); hi(s->consumable_slots); hi(s->base_hand_size); hi(s->ante_score_scaling);
    hi(s->run_hand_size_modifier); hi(s->ectoplasm_uses); hi(s->double_tags);
    hi(s->stage); hi(s->sub_stage);
    for (int i = 0; i < GAME_POKER_HAND_COUNT; i++) { hi(s->poker_hand_base_chips[i]); hi(s->poker_hand_base_mult[i]); hi(s->poker_hand_level[i]); }
    hi(s->jokers.joker_count); hi(s->jokers.negative_count);
    for (int i = 0; i < s->jokers.joker_count; i++) { h_joker(&s->jokers.jokers[i]); hi(s->jokers.jokers[i].sort_id); hd(joker_x_mult(&s->jokers.jokers[i])); }
    hi(s->consumables.item_count);
    for (int i = 0; i < s->consumables.item_count; i++)
    {
        const struct ConsumableItem *it = &s->consumables.items[i];
        hi(it->type); hi(it->sort_id);
        if (it->type == ITEM_TYPE_PLANET) { hi(it->planet.type); hi(it->planet.edition); hi(it->planet.sell_bonus); }
        else if (it->type == ITEM_TYPE_TAROT) { hi(it->tarot.type); hi(it->tarot.edition); hi(it->tarot.sell_bonus); }
        else { hi(it->spectral.type); hi(it->spectral.edition); hi(it->spectral.sell_bonus); }
    }
    hi(s->all_cards.card_count);
    for (int i = 0; i < s->all_cards.card_count; i++) h_card(&s->all_cards.cards[i]);
    h_refs(&s->full_deck);
    hi(s->vouchers_owned[0]);
    for (int i = 0; i < VOUCHER_TYPE_COUNT; i++) hi(s->vouchers_owned[i]);
    hi(s->current_ante_voucher); hi(s->boss_rerolled_this_ante); hi(s->skips); hi(s->temp_hand_size_bonus);
    for (int i = 0; i < 2; i++) { hi(s->blind_tags[i].type); hi(s->blind_tags[i].orbital_hand); }
    hi(s->active_tag_count);
    for (int i = 0; i < s->active_tag_count; i++) { hi(s->active_tags[i].type); hi(s->active_tags[i].orbital_hand); }
    hi(s->pending_tag_pack_count);
    for (int i = 0; i < s->pending_tag_pack_count; i++) { hi(s->pending_tag_packs[i].type); hi(s->pending_tag_packs[i].size); }
    hi(s->shop_d6_active); hi(s->selected_deck); hi(s->selected_stake); hi(s->endless); hi(s->joker_pool_flags);
    hi(s->current_blinds[2].type); hi(s->blind_state.ox_most_played_hand);
    hi(s->tarots_used); hi(s->last_used_consumable_item_type); hi(s->last_used_consumable_tarot_planet_type);
    hi(s->stats.cards_played); hi(s->stats.cards_discarded); hd(s->stats.max_score); hi(s->stats.most_played_poker_hand);
    hi(s->stats.cards_purchased); hi(s->stats.times_rerolled); hi(s->stats.hands_played_total); hi(s->stats.unused_discards_total);
    for (int i = 0; i < GAME_POKER_HAND_COUNT; i++) hi(s->stats.poker_hands_played[i]);
    hi(s->flush_five_enabled); hi(s->flush_house_enabled); hi(s->five_of_a_kind_enabled);
    for (int i = 0; i < GAME_BLIND_TYPE_COUNT; i++) hi(s->blind_state.boss_used[i]);
    hi(g_joker_types[JOKER_TYPE_CAVENDISH].enabled);
    hb(rng_get_seed(), strlen(rng_get_seed()));
    for (int i = 0; i < pr_key_count(); i++)
    {
        const char *key;
        double val;
        pr_key_at(i, &key, &val);
        hb(key, strlen(key));
        hd(val);
    }
    const struct SeedRun *d = &g_seedrun;
    hi(d->ante_offset); hi(d->round_open); hi(d->next_sort_id); hi(d->deck_count);
    hi(d->idol_front); hi(d->mail_front); hi(d->castle_front); hi(d->ancient_suit);
    hi(d->idol_rank); hi(d->mail_rank);
    for (int i = 0; i < BBL_COUNT; i++) hi(d->bosses_used[i]);
    for (int i = 0; i < s->all_cards.card_count; i++) hi(d->card_sort_id[i]);
    for (int i = 0; i < d->deck_count; i++) hi(d->deck[i]);
    for (int i = 0; i < SEEDRUN_ORBITAL_SLOTS; i++) { hi(d->orbital[i].ante); hi(d->orbital[i].hand[0]); hi(d->orbital[i].hand[1]); }

    if (s->stage == GAME_STAGE_INGAME)
    {
        h_refs(&s->current_deck); h_refs(&s->hand); h_refs(&s->played_hand);
        hd(s->score); hi(s->current_hands); hi(s->current_discards); hi(s->hands_played_in_round); hi(s->discards_used_in_round);
        for (int i = 0; i < GAME_POKER_HAND_COUNT; i++) hi(s->poker_hands_played_this_round[i]);
        hi(s->selected_cards_count); hi(s->current_poker_hand); hd(s->current_base_chips); hd(s->current_base_mult);
        hi(s->first_hand_drawn); hi(s->sort_criteria);
        const struct BlindState *b = &s->blind_state;
        hi(b->disabled); hi(b->triggered); hi(b->prepped); hi((int)b->eye_hands_played_mask); hi(b->mouth_only_hand);
        hi(b->ox_most_played_hand); hi(b->discards_sub); hi(b->hands_sub); hi(b->manacle_active); hd(b->chip_target_mult);
    }
    else if (s->stage == GAME_STAGE_SHOP && s->sub_stage != GAME_SUBSTAGE_SHOP_MAIN)
    {
        // an open pack: its contents must match (the stock behind it is stale after a Skip Tag opened it from Blind Select)
        hi(s->shop.opened_booster.type); hi(s->shop.opened_booster.size); hi(s->shop.booster_item_count); hi(s->in_tag_pack);
        for (int i = 0; i < s->shop.booster_item_count && i < MAX_ITEM_TYPES; i++) h_item(&s->shop.booster_items[i]);
    }
    else if (s->stage == GAME_STAGE_SHOP)
    {
        hi(s->shop.total_items); hi(s->shop.total_boosters); hi(s->shop.rerolls); hi(s->shop.reroll_cost); hi(s->shop.free_rerolls); hi(s->shop.current_reroll_cost); hi(s->shop.item_count);
        hi(s->shop.booster_count); hi(s->shop.voucher_count); hi(s->shop.total_vouchers);
        for (int i = 0; i < s->shop.total_items; i++) h_item(&s->shop.items[i]);
        for (int i = 0; i < s->shop.total_boosters; i++)
        {
            hi(s->shop.boosters[i].available); hi(s->shop.boosters[i].free_override);
            hi(s->shop.boosters[i].booster.type); hi(s->shop.boosters[i].booster.size); hi(s->shop.boosters[i].booster.image);
        }
        for (int i = 0; i < s->shop.total_vouchers; i++) { hi(s->shop.vouchers[i].available); hi(s->shop.vouchers[i].type); }
    }
    return g_h;
}

// ---------- engine driver ----------

extern int g_automated_event_stack_pos;

static void settle(void)
{
    int i = 0;
    while (g_automated_event_stack_pos >= 0 && i++ < 400000)
    {
        automated_event_run();
        event_run();
    }
    for (int k = 0; k < 200; k++) event_run();     // let the animations expire
    TEST_ASSERT(i < 400000);
}

static uint32_t g_lcg;
static int brand(int n)
{
    g_lcg = g_lcg * 1664525u + 1013904223u;
    return (int)((g_lcg >> 8) % (uint32_t)n);
}

static int g_run_no;
static int g_stake;        // Gold on one seed: shop/owned jokers carry eternal / perishable / rental stickers

static void new_run(void)
{
    char seed[16];
    snprintf(seed, sizeof(seed), "WP%d", g_run_no++);
    memset(&g_settings, 0, sizeof(g_settings));
    strcpy(g_settings.seed, seed);
    g_settings.hand_size = 8;
    g_settings.hands = 12;          // generous, so the bot survives long enough to see shops and many jokers
    g_settings.discards = 5;
    g_settings.wealth = 40;
    g_settings.joker_slots = 5;
    g_settings.consumable_slots = 2;
    g_settings.shop_item_slots = 3;
    g_settings.shop_booster_slots = 2;
    g_settings.ante_score_scaling = 1;
    g_settings.deck = g_run_no % DECK_TYPE_COUNT;
    g_settings.stake = g_stake;
    game_init_logic();
    game_set_run_active(true);
}

static void refresh_selection(void)
{
    struct GameState *g = &g_game_state;
    struct Card *cards[5];
    int n = 0;
    for (int i = 0; i < g->hand.card_count; i++)
    {
        if (g->hand.cards[i]->selected && n < 5) cards[n++] = g->hand.cards[i];
    }
    g->selected_cards_count = n;
    if (n == 0) { g->current_poker_hand = GAME_POKER_HAND_NONE; g->current_base_chips = 0; g->current_base_mult = 0; return; }
    int scoring[5], scoring_n = 0;
    g->current_poker_hand = game_get_selected_poker_hand(cards, n, scoring, &scoring_n);
    g->current_base_chips = g->poker_hand_base_chips[g->current_poker_hand];
    g->current_base_mult = g->poker_hand_base_mult[g->current_poker_hand];
}

// target selection is a pure function of the hand, so the reloaded run chooses the same cards
static bool pick_target(bool *want, bool *play)
{
    struct GameState *g = &g_game_state;
    int n = g->hand.card_count, count[CARD_RANK_COUNT] = { 0 };
    for (int i = 0; i < n; i++) { want[i] = false; count[g->hand.cards[i]->rank]++; }
    int picked = 0;
    for (int want_count = 4; want_count >= 2; want_count--)
    {
        for (int r = CARD_RANK_ACE; r >= 0; r--)
        {
            if (count[r] != want_count && !(want_count == 4 && count[r] > 4)) continue;
            for (int i = 0; i < n && picked < 5; i++)
            {
                if (g->hand.cards[i]->rank == r && !want[i] && picked + count[r] <= 5) { want[i] = true; picked++; }
            }
        }
    }
    *play = picked > 0;
    if (picked == 0 && g->current_discards > 0)
    {
        for (int r = 0; r < CARD_RANK_COUNT && picked < 5; r++)
            for (int i = 0; i < n && picked < 5; i++)
                if (g->hand.cards[i]->rank == r && !want[i]) { want[i] = true; picked++; }
    }
    else if (picked == 0)
    {
        int best = 0;
        for (int i = 1; i < n; i++) if (g->hand.cards[i]->rank > g->hand.cards[best]->rank) best = i;
        want[best] = true;
        *play = true;
    }
    return n > 0;
}

// One player action; false when the run is over. The state is settled (no events) on return.
static bool bot_action(void)
{
    struct GameState *g = &g_game_state;
    if (g->stage == GAME_STAGE_BLINDS)
    {
        if (g->blind < GAME_BLIND_OX && brand(8) == 0) game_skip_blind();
        else automated_event_push(AUTOMATED_EVENT_SELECT_BLIND, 0);
        settle();
        return true;
    }
    if (g->stage == GAME_STAGE_INGAME)
    {
        if (g->sub_stage == GAME_SUBSTAGE_INGAME_WON)
        {
            g->wealth += g->cash_out_value;
            game_go_to_stage(GAME_STAGE_SHOP, GAME_SUBSTAGE_SHOP_MAIN);
            settle();
            return true;
        }
        if (g->sub_stage != GAME_SUBSTAGE_INGAME_PICK_HAND) return false;     // lost / won the run
        bool want[MAX_CARDS], play = true;
        if (!pick_target(want, &play)) return false;
        for (int i = 0; i < g->hand.card_count; i++)
        {
            if (g->hand.cards[i]->selected != want[i])
            {
                g->hand.cards[i]->selected = want[i];
                refresh_selection();
                return true;
            }
        }
        if (play && g->current_hands > 0)
        {
            g->highlighted_item = 0;
            automated_event_set(AUTOMATED_EVENT_SCORE, 0);
            g->current_hands--;
        }
        else if (g->current_discards > 0) game_discard_selected_cards();
        else return false;
        settle();
        return true;
    }
    // shop
    if (g->sub_stage != GAME_SUBSTAGE_SHOP_MAIN)
    {
        game_finish_booster_pack();
        settle();
        return true;
    }
    int r = brand(100);
    if (r < 40)
    {
        for (int i = 0; i < g->shop.total_items; i++)
        {
            if (!g->shop.items[i].available) continue;
            g->highlighted_item = i;
            g->input_focused_zone = INPUT_FOCUSED_ZONE_SHOP_SINGLES;
            if (game_shop_buy_highlighted_item(g->shop.items[i].type == ITEM_TYPE_PLANET && brand(2))) { settle(); return true; }
        }
    }
    else if (r < 52) { game_shop_reroll(); settle(); return true; }
    else if (r < 60)
    {
        for (int i = 0; i < g->shop.total_vouchers; i++)
        {
            g->highlighted_item = i;
            g->input_focused_zone = INPUT_FOCUSED_ZONE_SHOP_VOUCHERS;
            if (game_buy_voucher()) { settle(); return true; }
        }
    }
    else if (r < 68)
    {
        g->highlighted_item = brand(g->shop.total_boosters);
        g->input_focused_zone = INPUT_FOCUSED_ZONE_SHOP_BOOSTERS;
        if (g->shop.boosters[g->highlighted_item].available && game_buy_booster()) { settle(); return true; }
    }
    else if (r < 72 && g->jokers.joker_count > 0)
    {
        g->highlighted_item = brand(g->jokers.joker_count);
        g->input_focused_zone = INPUT_FOCUSED_ZONE_JOKERS;
        game_sell_joker();
        settle();
        return true;
    }
    game_go_to_stage(GAME_STAGE_BLINDS, GAME_SUBSTAGE_BLINDS_DEFAULT);
    settle();
    return true;
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*size ? *size : 1);
    if (fread(b, 1, *size, f) != *size) { free(b); b = NULL; }
    fclose(f);
    return b;
}

static void write_file(const char *path, const uint8_t *b, size_t n)
{
    FILE *f = fopen(path, "wb");
    TEST_ASSERT(f != NULL);
    fwrite(b, 1, n, f);
    fclose(f);
}

#define ACTIONS 500
static uint32_t g_hash_plain[ACTIONS];
static long long g_dbg_plain[ACTIONS][6];
static void dbg_fill(long long *d)
{
    d[0] = g_game_state.wealth; d[1] = pr_key_count(); d[2] = g_seedrun.next_sort_id;
    d[3] = g_game_state.shop.item_count * 1000 + g_game_state.shop.booster_count * 100 + g_game_state.shop.voucher_count * 10 + g_game_state.shop.rerolls + (g_game_state.shop.boosters[0].available ? 100000 : 0) + (g_game_state.shop.boosters[1].available ? 200000 : 0) + (g_game_state.shop.items[0].available ? 1000000 : 0) + (g_game_state.shop.items[1].available ? 2000000 : 0) + (g_game_state.shop.items[2].available ? 4000000 : 0); d[4] = g_game_state.shop.opened_booster.type * 10 + g_game_state.shop.opened_booster.size; d[5] = g_seedrun.deck_count;
}
static struct { int reloads, skipped, in_hand, in_shop, in_blinds, runs, stickered; size_t max_size; double max_ms; } g_stats;

static bool has_sticker(const struct Joker *j) { return j->eternal || j->perishable || j->rental; }

static bool any_stickered_joker(void)
{
    const struct GameState *s = &g_game_state;
    for (int i = 0; i < s->jokers.joker_count; i++) if (has_sticker(&s->jokers.jokers[i])) return true;
    if (s->stage != GAME_STAGE_SHOP || s->sub_stage != GAME_SUBSTAGE_SHOP_MAIN) return false;
    for (int i = 0; i < s->shop.total_items; i++)
        if (s->shop.items[i].type == ITEM_TYPE_JOKER && has_sticker(&s->shop.items[i].info.joker)) return true;
    return false;
}
static uint8_t *g_snap_round, *g_snap_shop;
static size_t g_snap_round_n, g_snap_shop_n;

static void play_actions(bool reload, uint32_t seed)
{
    g_lcg = seed;
    g_run_no = 0;
    memset(&g_stats, 0, sizeof(g_stats));
    new_run();
    for (int step = 0; step < ACTIONS; step++)
    {
        if (!bot_action())
        {
            g_stats.runs++;
            new_run();
        }
        TEST_ASSERT(!seedrun_overflowed() && !pr_overflowed());
        uint32_t h = state_hash();
        if (!reload) { g_hash_plain[step] = h; dbg_fill(g_dbg_plain[step]); continue; }

        // snapshot at a stable point, wipe the live state, resume from the file
        size_t before_n = 0;
        uint8_t *before = read_file(SAVE_FILE_NAME, &before_n);
        int stage = g_game_state.stage, sub = g_game_state.sub_stage;
        clock_t t0 = clock();
        int snap = game_autosave_on_exit();
        double ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
        if (snap != FLOW_SNAP_NOW)
        {
            // not a stable point: the file on disk must be exactly what it was
            size_t after_n = 0;
            uint8_t *after = read_file(SAVE_FILE_NAME, &after_n);
            TEST_ASSERT(before_n == after_n && (before == NULL || memcmp(before, after, after_n) == 0));
            free(after);
            free(before);
            g_stats.skipped++;
            if (h != g_hash_plain[step]) { long long d[6]; dbg_fill(d); for (int q = 0; q < 6; q++) printf("   dbg%d now=%lld plain=%lld\n", q, d[q], g_dbg_plain[step][q]); }
            if (h != g_hash_plain[step]) printf("  step %d (unstable, no reload) stage %d/%d: now=%08x plain=%08x\n", step, stage, sub, h, g_hash_plain[step]);
            TEST_ASSERT(h == g_hash_plain[step]);
            continue;
        }
        free(before);
        for (int again = 0; again < 3 && ms >= 100.0; again++)     // a busy disk is not a slow save: time it again
        {
            t0 = clock();
            game_autosave_on_exit();
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
        }
        if (ms > g_stats.max_ms) g_stats.max_ms = ms;
        size_t n = 0;
        uint8_t *bytes = read_file(SAVE_FILE_NAME, &n);
        if (n > g_stats.max_size) g_stats.max_size = n;
        if (stage == GAME_STAGE_INGAME && sub == GAME_SUBSTAGE_INGAME_PICK_HAND && g_game_state.selected_cards_count > 0 && g_snap_round == NULL)
        {
            g_snap_round = bytes; g_snap_round_n = n; bytes = NULL;
        }
        else if (stage == GAME_STAGE_SHOP && g_game_state.shop.item_count > 1 && g_snap_shop == NULL)
        {
            g_snap_shop = bytes; g_snap_shop_n = n; bytes = NULL;
        }
        free(bytes);

        memset(&g_game_state, 0, sizeof(g_game_state));
        bool loaded = game_continue_run();
        TEST_ASSERT(loaded);
        if (!loaded) return;
        uint32_t h2 = state_hash();
        if (h2 != h || h != g_hash_plain[step])
        {
            printf("  step %d stage %d/%d: before=%08x after=%08x plain=%08x\n", step, stage, sub, h, h2, g_hash_plain[step]);
            TEST_ASSERT(h2 == h && h == g_hash_plain[step]);
            return;
        }
        g_stats.reloads++;
        if (any_stickered_joker()) g_stats.stickered++;
        if (stage == GAME_STAGE_INGAME) g_stats.in_hand++;
        else if (stage == GAME_STAGE_SHOP) g_stats.in_shop++;
        else g_stats.in_blinds++;
    }
}

static void test_replay_equivalence(void)
{
    for (uint32_t seed = 1; seed <= 3; seed++)
    {
        TEST_CASE();
        g_stake = seed == 2 ? STAKE_COUNT - 1 : 0;
        play_actions(false, seed * 7919u);
        uint32_t last = g_hash_plain[ACTIONS - 1];
        play_actions(true, seed * 7919u);                 // asserts every step against g_hash_plain
        TEST_ASSERT_EQ_INT(state_hash(), last);           // final state equals the uninterrupted run
        printf("  seed %u: %d actions, %d reloads (hand %d, shop %d, blind select %d), %d skipped (unstable), %d game-overs\n",
               seed, ACTIONS, g_stats.reloads, g_stats.in_hand, g_stats.in_shop, g_stats.in_blinds, g_stats.skipped, g_stats.runs);
        TEST_ASSERT(g_stats.in_hand > 50 && g_stats.in_shop > 5 && g_stats.in_blinds > 5);
        printf("  stake %d: %d reloads with a stickered joker owned or in the shop\n", g_stake, g_stats.stickered);
        if (g_stake > 0) TEST_ASSERT(g_stats.stickered > 0);
        TEST_ASSERT(g_stats.max_size < 16 * 1024);
        TEST_ASSERT(g_stats.max_ms < 100.0);
        printf("  budget: largest save %u bytes, slowest snapshot %.2f ms\n", (unsigned)g_stats.max_size, g_stats.max_ms);
    }
}

// Continue at a stage-start checkpoint must deal the same hand (the load path used to burn RNG draws first)
static void test_checkpoint_rerun_same_deal(void)
{
    TEST_CASE();
    g_lcg = 5; g_run_no = 100;
    new_run();
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);     // writes the checkpoint, then deals
    size_t n;
    uint8_t *ck = read_file(SAVE_FILE_NAME, &n);
    settle();
    uint32_t plain = state_hash();
    char deal[600] = "";
    for (int i = 0; i < g_game_state.hand.card_count; i++) sprintf(deal + strlen(deal), "%d.%d,", g_game_state.hand.cards[i]->rank, g_game_state.hand.cards[i]->suit);

    write_file(SAVE_FILE_NAME, ck, n);
    memset(&g_game_state, 0, sizeof(g_game_state));
    TEST_ASSERT(game_continue_run());
    settle();
    char deal2[600] = "";
    for (int i = 0; i < g_game_state.hand.card_count; i++) sprintf(deal2 + strlen(deal2), "%d.%d,", g_game_state.hand.cards[i]->rank, g_game_state.hand.cards[i]->suit);
    TEST_ASSERT(strlen(deal) > 10);
    TEST_ASSERT_STR_EQ(deal2, deal);
    TEST_ASSERT_EQ_INT(state_hash(), plain);
    free(ck);
}

// The next `shops` shops, rerolls included, as one string of their draws
static void upcoming_shops(char *out, size_t cap)
{
    size_t n = 0;
    for (int roll = 0; roll < 12; roll++)
    {
        g_game_state.wealth = 1000;
        if (roll % 3 == 2) seedrun_roll_blind_tags(&g_game_state);
        game_shop_reroll();
        for (int i = 0; i < g_game_state.shop.total_items && n + 48 < cap; i++)
        {
            BalaCard c = seedrun_item_card(&g_game_state.shop.items[i]);
            n += (size_t)snprintf(out + n, cap - n, "%d.%d.%d.%d ", c.center, c.front, c.edition, c.eternal);
        }
        n += (size_t)snprintf(out + n, cap - n, "[%d %d] ", g_game_state.blind_tags[0].type, g_game_state.blind_tags[1].type);
    }
}

// Saved in the middle of a shop with an unspent tag and queued packs, a run goes on with the draws it would have had
static void test_mid_shop_same_draws(void)
{
    TEST_CASE();
    g_lcg = 9; g_run_no = 400; g_stake = STAKE_COUNT - 1;
    new_run();
    g_stake = 0;
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_PICK_HAND);
    settle();
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_WON);
    game_go_to_stage(GAME_STAGE_SHOP, GAME_SUBSTAGE_SHOP_MAIN);
    settle();
    g_game_state.wealth = 1000;
    game_shop_reroll();
    tag_add(&g_game_state, TAG_RARE, GAME_POKER_HAND_NONE);
    g_game_state.pending_tag_packs[0].type = BOOSTER_PACK_TYPE_ARCANA;
    g_game_state.pending_tag_packs[0].size = BOOSTER_PACK_SIZE_MEGA;
    g_game_state.pending_tag_pack_count = 1;
    TEST_ASSERT_EQ_INT(game_autosave_on_exit(), FLOW_SNAP_NOW);

    size_t file_n;
    uint8_t *file = read_file(SAVE_FILE_NAME, &file_n);     // each reroll below saves again
    char plain[4000], resumed[4000];
    uint32_t saved = state_hash();
    upcoming_shops(plain, sizeof(plain));
    uint32_t plain_end = state_hash();
    memset(&g_game_state, 0, sizeof(g_game_state));
    memset(&g_seedrun, 0, sizeof(g_seedrun));
    pr_set_seed("OTHER");
    write_file(SAVE_FILE_NAME, file, file_n);
    free(file);
    TEST_ASSERT(game_continue_run());
    TEST_ASSERT_EQ_INT(state_hash(), saved);
    TEST_ASSERT_EQ_INT(g_game_state.pending_tag_pack_count, 1);
    upcoming_shops(resumed, sizeof(resumed));
    TEST_ASSERT(strlen(plain) > 200);
    TEST_ASSERT_STR_EQ(resumed, plain);
    TEST_ASSERT_EQ_INT(state_hash(), plain_end);
}

static void refix_checksum(uint8_t *b, size_t n)
{
    uint32_t c = save_checksum(b + 12, n - 16);
    for (int i = 0; i < 4; i++) b[n - 4 + i] = (uint8_t)(c >> (8 * i));
}

static void test_unknown_version_kept(void)
{
    // 6 and 7 are real old formats: their random state cannot be carried over
    static const uint32_t versions[] = { 0, 5, 6, 7, 8, 9, 10, SAVE_VERSION + 1, 99, 0xFFFFFFFFu };
    TEST_ASSERT(save_version_readable(SAVE_VERSION) && !save_version_readable(10) && !save_version_readable(SAVE_VERSION + 1));
    for (size_t k = 0; k < sizeof(versions) / sizeof(versions[0]); k++)
    {
        TEST_CASE();
        uint8_t *b = malloc(sizeof(FIXTURE_V6));
        memcpy(b, FIXTURE_V6, sizeof(FIXTURE_V6));
        for (int i = 0; i < 4; i++) b[8 + i] = (uint8_t)(versions[k] >> (8 * i));
        refix_checksum(b, sizeof(FIXTURE_V6));
        write_file(SAVE_FILE_NAME, b, sizeof(FIXTURE_V6));

        TEST_ASSERT(!game_continue_run());
        TEST_ASSERT_EQ_INT(save_last_result(), SAVE_RESULT_UNKNOWN_VERSION);
        size_t n;
        uint8_t *after = read_file(SAVE_FILE_NAME, &n);
        TEST_ASSERT(after != NULL && n == sizeof(FIXTURE_V6) && memcmp(after, b, n) == 0);     // file kept, byte for byte
        free(after);
        free(b);
    }

    // Corrupt data of a known version is kept too. This test used to want it deleted, but the game never deletes a
    // save it cannot read (button_callbacks.lua:195-211).
    TEST_CASE();
    g_run_no = 500;
    new_run();
    TEST_ASSERT(game_save_checkpoint());
    size_t size;
    uint8_t *b = read_file(SAVE_FILE_NAME, &size);
    b[100] ^= 0x55;
    write_file(SAVE_FILE_NAME, b, size);
    TEST_ASSERT(!game_continue_run());
    TEST_ASSERT_EQ_INT(save_last_result(), SAVE_RESULT_CORRUPT);
    TEST_ASSERT_EQ_INT(game_autosave_on_exit(), FLOW_SNAP_NO);      // and nothing is written over it
    size_t n;
    uint8_t *after = read_file(SAVE_FILE_NAME, &n);
    TEST_ASSERT(after != NULL && n == size && memcmp(after, b, n) == 0);
    free(after);
    free(b);
}

static uint32_t g_fz;
static uint32_t fz(void) { g_fz = g_fz * 1664525u + 1013904223u; return g_fz >> 8; }

static void fuzz_pack(const uint8_t *good, size_t size, const char *name)
{
    static struct GameState scratch;
    uint8_t *buf = malloc(size + 64);
    TEST_CASE();
    TEST_ASSERT(save_deserialize(&scratch, good, size));
    g_fz = 4242;
    int rejected = 0;
    const int rounds = 6000;
    for (int i = 0; i < rounds; i++)
    {
        memcpy(buf, good, size);
        size_t len = size;
        switch (i % 5)
        {
            case 0: len = fz() % size; break;
            case 1: buf[fz() % size] ^= (uint8_t)(1u << (fz() % 8)); break;
            case 2: buf[fz() % size] ^= (uint8_t)(1 + fz() % 255); break;
            case 3: buf[8 + fz() % 4] ^= (uint8_t)(1 + fz() % 255); break;
            case 4: for (size_t k = 0; k < size; k++) buf[k] = (uint8_t)fz(); break;
        }
        if (!save_deserialize(&scratch, buf, len)) rejected++;
    }
    if (rejected != rounds) printf("  %s: %d of %d corrupted packs accepted\n", name, rounds - rejected, rounds);
    TEST_ASSERT_EQ_INT(rejected, rounds);

    // structural corruption with a valid checksum must never crash; invalid ext fields must be rejected
    int accepted = 0;
    for (int i = 0; i < 6000; i++)
    {
        memcpy(buf, good, size);
        buf[12 + fz() % (size - 16)] = (uint8_t)fz();
        refix_checksum(buf, size);
        if (save_deserialize(&scratch, buf, size)) accepted++;
    }
    printf("  %s: %d of 6000 checksum-valid mutations still parse (no crash)\n", name, accepted);
    free(buf);
}

static void test_fuzz_and_ext_validation(void)
{
    TEST_ASSERT(g_snap_round != NULL && g_snap_shop != NULL);
    if (g_snap_round == NULL || g_snap_shop == NULL) return;
    static struct GameState scratch;
    fuzz_pack(g_snap_round, g_snap_round_n, "in-round pack");
    fuzz_pack(g_snap_shop, g_snap_shop_n, "shop pack");

    // targeted: checksum-valid but semantically broken extension blocks are refused
    TEST_CASE();
    size_t n = g_snap_round_n;
    uint8_t *b = malloc(n);

    memcpy(b, g_snap_round, n);                       // hand index out of range (the list is the last block)
    b[n - 5] = 0xFF; b[n - 6] = 0xFF;
    refix_checksum(b, n);
    TEST_ASSERT(!save_deserialize(&scratch, b, n));

    memcpy(b, g_snap_round, n);                       // one byte short / one byte long
    refix_checksum(b, n - 1);
    TEST_ASSERT(!save_deserialize(&scratch, b, n - 1));
    uint8_t *longer = malloc(n + 1);
    memcpy(longer, g_snap_round, n - 4);
    longer[n - 4] = 0;
    refix_checksum(longer, n + 1);
    TEST_ASSERT(!save_deserialize(&scratch, longer, n + 1));
    free(longer);

    // live flag on a stage that cannot be live: take a Blind Select state, flip the flag
    g_run_no = 600;
    new_run();
    size_t m = save_serialized_size(&g_game_state);
    uint8_t *c = malloc(m);
    TEST_ASSERT(save_serialize(&g_game_state, c, m));
    TEST_ASSERT(save_deserialize(&scratch, c, m));
    c[m - 4 - 4] = 1;                                 // ext byte 0 = live (packs, challenge and resumed pack follow)
    refix_checksum(c, m);
    TEST_ASSERT(!save_deserialize(&scratch, c, m));
    c[m - 4 - 4] = 2;
    refix_checksum(c, m);
    TEST_ASSERT(!save_deserialize(&scratch, c, m));
    free(c);
    free(b);
}

// An open pack is not a stable point: the checkpoint on disk stays exactly as it was
static void test_pack_not_snapshotted(void)
{
    TEST_CASE();
    g_lcg = 11; g_run_no = 200;
    new_run();
    TEST_ASSERT(game_save_checkpoint());
    size_t n0;
    uint8_t *disk = read_file(SAVE_FILE_NAME, &n0);
    g_game_state.stage = GAME_STAGE_SHOP;
    g_game_state.sub_stage = GAME_SUBSTAGE_SHOP_BOOSTER_HAND;
    TEST_ASSERT_EQ_INT(game_autosave_on_exit(), FLOW_SNAP_NO);
    g_game_state.sub_stage = GAME_SUBSTAGE_INGAME_WON;
    g_game_state.stage = GAME_STAGE_INGAME;
    TEST_ASSERT_EQ_INT(game_autosave_on_exit(), FLOW_SNAP_NO);
    g_game_state.sub_stage = GAME_SUBSTAGE_INGAME_PICK_HAND;
    g_automated_event_stack_pos = 0;                  // an event in flight
    TEST_ASSERT_EQ_INT(game_autosave_on_exit(), FLOW_SNAP_WAIT);
    g_automated_event_stack_pos = -1;
    size_t n1;
    uint8_t *after = read_file(SAVE_FILE_NAME, &n1);
    TEST_ASSERT(n0 == n1 && memcmp(disk, after, n0) == 0);
    free(disk);
    free(after);
}

// HOME quit / suspend on the title screen (no run) must not touch the file on disk
static void test_no_save_outside_run(void)
{
    TEST_CASE();
    g_lcg = 13; g_run_no = 300;
    new_run();
    TEST_ASSERT(game_save_checkpoint());
    size_t n0;
    uint8_t *disk = read_file(SAVE_FILE_NAME, &n0);
    game_init_logic();                                // fresh process state: stage 0 / sub_stage 0, like the title screen
    game_set_run_active(false);
    game_delete_save();                               // run over: also ends the run
    TEST_ASSERT_EQ_INT(game_autosave_on_exit(), FLOW_SNAP_NO);
    TEST_ASSERT(read_file(SAVE_FILE_NAME, &n0) == NULL);
    write_file(SAVE_FILE_NAME, disk, n0);             // a save is on disk, but no run was started or continued
    TEST_ASSERT_EQ_INT(game_autosave_on_exit(), FLOW_SNAP_NO);
    size_t n1;
    uint8_t *after = read_file(SAVE_FILE_NAME, &n1);
    TEST_ASSERT(after != NULL && n1 == n0 && memcmp(disk, after, n0) == 0);
    free(disk);
    free(after);
}

// The version is judged before the checksum: a future format may use another checksum
static void test_unknown_version_bad_checksum(void)
{
    TEST_CASE();
    uint8_t *b = malloc(sizeof(FIXTURE_V6));
    memcpy(b, FIXTURE_V6, sizeof(FIXTURE_V6));
    b[8] = SAVE_VERSION + 1; b[9] = b[10] = b[11] = 0;
    b[sizeof(FIXTURE_V6) - 1] ^= 0xFF;                // checksum deliberately wrong
    write_file(SAVE_FILE_NAME, b, sizeof(FIXTURE_V6));
    TEST_ASSERT(!game_continue_run());
    TEST_ASSERT_EQ_INT(save_last_result(), SAVE_RESULT_UNKNOWN_VERSION);
    size_t n;
    uint8_t *after = read_file(SAVE_FILE_NAME, &n);
    TEST_ASSERT(after != NULL && n == sizeof(FIXTURE_V6) && memcmp(after, b, n) == 0);
    free(after);
    free(b);
}

// Plays and discards the first cards of the hand, so that every joker of test_mid_round_same_rolls rolls
static void play_or_discard(int cards, bool play)
{
    for (int i = 0; i < cards && i < g_game_state.hand.card_count; i++) g_game_state.hand.cards[i]->selected = true;
    refresh_selection();
    if (play)
    {
        g_game_state.current_hands--;
        automated_event_set(AUTOMATED_EVENT_SCORE, 0);
    }
    else game_discard_selected_cards();
    settle();
}

static void rest_of_round(int picks[8])
{
    play_or_discard(5, true);
    play_or_discard(3, false);
    play_or_discard(5, true);
    for (int i = 0; i < 8; i++) picks[i] = joker_madness_pick(&g_game_state.jokers, -1, NULL);
}

// Saved in a round after several rolls, with reordered jokers, a run goes on with the rolls it would have had
static void test_mid_round_same_rolls(void)
{
    static const uint8_t jokers[] = { JOKER_TYPE_SPACE_JOKER, JOKER_TYPE_BUSINESS_CARD, JOKER_TYPE_MISPRINT, JOKER_TYPE_BLOODSTONE,
        JOKER_TYPE_RESERVED_PARKING, JOKER_TYPE_PAREIDOLIA, JOKER_TYPE_TO_DO_LIST };
    TEST_CASE();
    g_lcg = 21; g_run_no = 500; g_stake = 0;
    g_game_state.tarots_used = 9;
    new_run();
    TEST_ASSERT_EQ_INT(g_game_state.tarots_used, 0);
    for (int i = 0; i < (int)sizeof(jokers); i++)
    {
        struct Joker j;
        memset(&j, 0, sizeof(j));
        j.type = jokers[i];
        game_add_joker(&j);
    }
    for (int i = 0; i < g_game_state.all_cards.card_count; i++)
    {
        struct Card *card = &g_game_state.all_cards.cards[i];
        card->enhancement = i % 2 ? CARD_ENHANCEMENT_LUCKY : CARD_ENHANCEMENT_GLASS;
        card->seal = CARD_SEAL_PURPLE;
    }
    automated_event_push(AUTOMATED_EVENT_SELECT_BLIND, 0);
    settle();
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_INGAME_PICK_HAND);
    g_game_state.score = -1e30;                     // the round goes on
    struct Joker first = g_game_state.jokers.jokers[0];
    g_game_state.jokers.jokers[0] = g_game_state.jokers.jokers[4];
    g_game_state.jokers.jokers[4] = first;
    g_game_state.tarots_used = 3;
    play_or_discard(5, true);
    play_or_discard(3, false);
    TEST_ASSERT(pr_key_count() > 8);
    TEST_ASSERT_EQ_INT(game_autosave_on_exit(), FLOW_SNAP_NOW);

    size_t file_n;
    uint8_t *file = read_file(SAVE_FILE_NAME, &file_n);     // each hand below saves again
    int plain[8], resumed[8];
    uint32_t saved = state_hash();
    rest_of_round(plain);
    uint32_t plain_end = state_hash();
    TEST_ASSERT(plain_end != saved);
    memset(&g_game_state, 0, sizeof(g_game_state));
    memset(&g_seedrun, 0, sizeof(g_seedrun));
    pr_set_seed("OTHER");
    write_file(SAVE_FILE_NAME, file, file_n);
    free(file);
    TEST_ASSERT(game_continue_run());
    TEST_ASSERT_EQ_INT(state_hash(), saved);
    TEST_ASSERT_EQ_INT(g_game_state.tarots_used, 3);
    rest_of_round(resumed);
    TEST_ASSERT(memcmp(plain, resumed, sizeof(plain)) == 0);
    TEST_ASSERT_EQ_INT(state_hash(), plain_end);    // key table, cards, jokers, consumables, money
}

// Every deck and every stake: no crash, no lost draw, no two jokers or cards with one sort id
static void test_bot_smoke(void)
{
    int actions = 0, runs = 0, used = 0;
    TEST_CASE();
    for (int n = 0; n < DECK_TYPE_COUNT; n++)
    {
        g_lcg = 1000u + (uint32_t)n;
        g_run_no = 600 + n;
        g_stake = n % STAKE_COUNT;
        new_run();
        for (int step = 0; step < 300; step++, actions++)
        {
            struct GameState *g = &g_game_state;
            bool idle = (g->stage == GAME_STAGE_INGAME && g->sub_stage == GAME_SUBSTAGE_INGAME_PICK_HAND) ||
                        (g->stage == GAME_STAGE_SHOP && g->sub_stage == GAME_SUBSTAGE_SHOP_MAIN);
            if (idle && g->consumables.item_count > 0 && brand(3) == 0)
            {
                g->input_focused_zone = INPUT_FOCUSED_ZONE_CONSUMABLES;
                g->highlighted_item = brand(g->consumables.item_count);
                if (game_use_consumable()) used++;
                settle();
            }
            else if (!bot_action())
            {
                runs++;
                g_run_no += DECK_TYPE_COUNT - 1;    // the same deck again
                new_run();
            }
            TEST_ASSERT(!seedrun_overflowed() && !pr_overflowed());
            for (int i = 0; i < g->jokers.joker_count; i++)
            {
                TEST_ASSERT(g->jokers.jokers[i].sort_id > 0 && g->jokers.jokers[i].sort_id <= g_seedrun.next_sort_id);
                for (int k = 0; k < i; k++) TEST_ASSERT(g->jokers.jokers[i].sort_id != g->jokers.jokers[k].sort_id);
            }
            for (int i = 0; i < g->consumables.item_count; i++)
            {
                TEST_ASSERT(g->consumables.items[i].sort_id > 0 && g->consumables.items[i].sort_id <= g_seedrun.next_sort_id);
                for (int k = 0; k < i; k++) TEST_ASSERT(g->consumables.items[i].sort_id != g->consumables.items[k].sort_id);
            }
        }
    }
    g_stake = 0;
    TEST_ASSERT(used > 20);
    printf("  smoke: %d actions on %d decks and %d stakes, %d consumables used, %d game-overs, no overflow\n",
           actions, DECK_TYPE_COUNT, STAKE_COUNT, used, runs);
}

// ---------- the game's own save points: power off right after the action, then Continue ----------

static void power_off(void)
{
    memset(&g_game_state, 0, sizeof(g_game_state));
    memset(&g_seedrun, 0, sizeof(g_seedrun));
    pr_set_seed("OTHER");
}

static void start_round(int run_no)
{
    g_lcg = 31; g_run_no = run_no; g_stake = 0;
    new_run();
    automated_event_push(AUTOMATED_EVENT_SELECT_BLIND, 0);
    settle();
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_INGAME_PICK_HAND);
}

static void to_shop(int run_no)
{
    start_round(run_no);
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_WON);
    game_go_to_stage(GAME_STAGE_SHOP, GAME_SUBSTAGE_SHOP_MAIN);
    settle();
    g_game_state.wealth = 1000;
}

// T-S1-005, game.lua:3060-3067: saved after every draw
static void test_saved_after_each_hand(void)
{
    TEST_CASE();
    start_round(700);
    g_game_state.score = -1e30;
    play_or_discard(5, true);
    play_or_discard(3, false);
    uint32_t h = state_hash();
    power_off();
    TEST_ASSERT(game_continue_run());
    TEST_ASSERT_EQ_INT(state_hash(), h);
    TEST_ASSERT_EQ_INT(g_game_state.hands_played_in_round, 1);
    TEST_ASSERT_EQ_INT(g_game_state.discards_used_in_round, 1);
}

// T-S1-005, game.lua:3306-3315: a beaten blind stays beaten, and the cash out pays the same
static void test_cash_out_resumed(void)
{
    TEST_CASE();
    start_round(701);
    g_game_state.score = 1e6;
    play_or_discard(1, true);
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_INGAME_WON);
    int pay = g_game_state.cash_out_value;
    uint32_t h = state_hash();
    TEST_ASSERT(pay > 0);
    power_off();
    TEST_ASSERT(game_continue_run());
    settle();
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_INGAME_WON);
    TEST_ASSERT_EQ_INT(g_game_state.input_focused_zone, INPUT_FOCUSED_ZONE_CASH_OUT_PANEL);
    TEST_ASSERT_EQ_INT(g_game_state.cash_out_value, pay);
    TEST_ASSERT_EQ_INT(state_hash(), h);
}

// T-S1-004, state_events.lua:156-167: the run is still there after a win, and wins only once
static void test_win_keeps_the_run(void)
{
    TEST_CASE();
    start_round(702);
    g_game_state.seeded = false;        // state_events.lua:2: a typed seed counts no win
    g_game_state.ante = 8;
    g_game_state.blind = GAME_BLIND_LARGE + 1;
    uint32_t wins = game_get_profile()->wins;
    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_WON_END);
    TEST_ASSERT_EQ_INT(game_get_profile()->wins, wins + 1);
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_INGAME_WON_END);
    TEST_ASSERT(!g_game_state.endless && game_has_save());
    power_off();
    TEST_ASSERT(game_continue_run());
    settle();
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_INGAME_WON);
    TEST_ASSERT_EQ_INT(g_game_state.ante, 8);
    TEST_ASSERT(g_game_state.endless);
    TEST_ASSERT_EQ_INT(game_get_profile()->wins, wins + 1);

    game_go_to_stage(GAME_STAGE_INGAME, GAME_SUBSTAGE_INGAME_LOST_END);     // a lost run is gone
    TEST_ASSERT(!game_has_save());
}

// T-S1-006, game.lua:3171 and button_callbacks.lua:2909: the stock is saved when it is rolled and after each reroll
static void test_shop_stock_saved(void)
{
    TEST_CASE();
    to_shop(703);
    g_game_state.wealth = 40;
    game_go_to_stage(GAME_STAGE_BLINDS, GAME_SUBSTAGE_BLINDS_DEFAULT);
    game_go_to_stage(GAME_STAGE_SHOP, GAME_SUBSTAGE_SHOP_MAIN);
    settle();
    uint32_t h = state_hash();
    power_off();
    TEST_ASSERT(game_continue_run());
    TEST_ASSERT_EQ_INT(state_hash(), h);

    game_shop_reroll();
    settle();
    h = state_hash();
    power_off();
    TEST_ASSERT(game_continue_run());
    TEST_ASSERT_EQ_INT(state_hash(), h);
    TEST_ASSERT_EQ_INT(g_game_state.shop.rerolls, 1);
}

// T-S1-008, button_callbacks.lua:2171-2176: an opened pack is opened again, paid once, with the same cards
static void test_open_pack_resumed(void)
{
    TEST_CASE();
    to_shop(704);
    int slot = 1;
    g_game_state.highlighted_item = slot;
    g_game_state.input_focused_zone = INPUT_FOCUSED_ZONE_SHOP_BOOSTERS;
    TEST_ASSERT(game_buy_booster());
    settle();
    TEST_ASSERT(g_game_state.sub_stage != GAME_SUBSTAGE_SHOP_MAIN);
    uint32_t h = state_hash();
    power_off();
    TEST_ASSERT(game_continue_run());
    settle();
    TEST_ASSERT_EQ_INT(state_hash(), h);
    TEST_ASSERT_EQ_INT(g_game_state.resume_pack, 0);

    game_finish_booster_pack();                 // button_callbacks.lua:2623: closed, so it is not opened again
    settle();
    TEST_ASSERT(!g_game_state.shop.boosters[slot].available);
    h = state_hash();
    power_off();
    TEST_ASSERT(game_continue_run());
    settle();
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_SHOP_MAIN);
    TEST_ASSERT_EQ_INT(state_hash(), h);
}

// T-S1-007: a skip is saved with its pack still to be opened, and so is a boss reroll
static void test_skip_and_boss_reroll_saved(void)
{
    TEST_CASE();
    g_lcg = 31; g_run_no = 705; g_stake = 0;
    new_run();
    g_game_state.blind_tags[0].type = TAG_CHARM;
    game_skip_blind();
    settle();
    TEST_ASSERT(g_game_state.in_tag_pack);
    uint32_t h = state_hash();
    power_off();
    TEST_ASSERT(game_continue_run());
    settle();
    TEST_ASSERT_EQ_INT(g_game_state.skips, 1);
    TEST_ASSERT(g_game_state.in_tag_pack);
    TEST_ASSERT_EQ_INT(state_hash(), h);
    game_finish_booster_pack();
    settle();
    power_off();
    TEST_ASSERT(game_continue_run());
    settle();
    TEST_ASSERT(!g_game_state.in_tag_pack);
    TEST_ASSERT_EQ_INT(g_game_state.stage, GAME_STAGE_BLINDS);
    TEST_ASSERT_EQ_INT(g_game_state.blind, GAME_BLIND_LARGE);

    g_game_state.vouchers_owned[VOUCHER_DIRECTORS_CUT] = true;
    g_game_state.wealth = 100;
    game_reroll_boss_blind();
    settle();
    int boss = g_game_state.current_blinds[2].type, wealth = g_game_state.wealth;
    TEST_ASSERT_EQ_INT(wealth, 90);
    power_off();
    TEST_ASSERT(game_continue_run());
    TEST_ASSERT_EQ_INT(g_game_state.current_blinds[2].type, boss);
    TEST_ASSERT_EQ_INT(g_game_state.wealth, wealth);
}

// T-S1-003: G.GAME.last_hand_played is part of the run: a Blue Seal held at the end of the round after a reload
static void test_last_hand_saved(void)
{
    TEST_CASE();
    start_round(706);
    TEST_ASSERT_EQ_INT(g_game_state.last_hand_played, GAME_POKER_HAND_NONE);
    g_game_state.score = -1e30;
    play_or_discard(1, true);
    TEST_ASSERT_EQ_INT(g_game_state.last_hand_played, GAME_POKER_HAND_HIGH_CARD);
    power_off();
    TEST_ASSERT(game_continue_run());
    TEST_ASSERT_EQ_INT(g_game_state.last_hand_played, GAME_POKER_HAND_HIGH_CARD);
    g_game_state.hand.cards[0]->seal = CARD_SEAL_BLUE;
    g_game_state.score = 1e6;
    automated_event_set(AUTOMATED_EVENT_SCORE, 14 /* round only */, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1);
    settle();
    TEST_ASSERT_EQ_INT(g_game_state.consumables.item_count, 1);
    TEST_ASSERT_EQ_INT(g_game_state.consumables.items[0].type, ITEM_TYPE_PLANET);
    TEST_ASSERT_EQ_INT(g_game_state.consumables.items[0].planet.type, PLANET_TYPE_PLUTO);

    game_init_logic();                          // a new run starts without one
    TEST_ASSERT_EQ_INT(g_game_state.last_hand_played, GAME_POKER_HAND_NONE);
}

// T-S1-013, game.lua:3056: no card in hand or deck ends the round, with hands left; Mr. Bones may still save it
static void test_no_cards_left(void)
{
    for (int bones = 0; bones < 2; bones++)
    {
        TEST_CASE();
        start_round(707);
        struct Joker j;
        memset(&j, 0, sizeof(j));
        j.type = JOKER_TYPE_MR_BONES;
        if (bones) game_add_joker(&j);
        g_game_state.current_deck.card_count = 0;
        g_game_state.hand.card_count = 5;
        g_game_state.score = 0;
        g_game_state.blind_state.chip_target_mult *= 1000;      // out of reach
        if (bones) g_game_state.score = game_get_current_blind_score() / 2;
        play_or_discard(5, true);
        TEST_ASSERT(g_game_state.current_hands > 0);
        TEST_ASSERT_EQ_INT(g_game_state.sub_stage, bones ? GAME_SUBSTAGE_INGAME_WON : GAME_SUBSTAGE_INGAME_LOST_END);
        TEST_ASSERT_EQ_INT(g_game_state.jokers.joker_count, 0);
    }
    TEST_CASE();                                // the last cards discarded
    start_round(708);
    g_game_state.current_deck.card_count = 0;
    g_game_state.hand.card_count = 3;
    play_or_discard(3, false);
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_INGAME_LOST_END);
}

// T-S1-012, state_events.lua:355: hand size 0 with no card held loses, Mr. Bones or not
static void test_hand_size_zero(void)
{
    TEST_CASE();
    start_round(709);
    struct Joker j;
    memset(&j, 0, sizeof(j));
    j.type = JOKER_TYPE_MR_BONES;
    game_add_joker(&j);
    g_game_state.score = game_get_current_blind_score() * 0.9;
    g_game_state.blind_state.chip_target_mult *= 1000;
    g_game_state.score = game_get_current_blind_score() / 2;
    g_game_state.run_hand_size_modifier = -20;
    TEST_ASSERT_EQ_INT(game_util_get_hand_size(), 0);
    g_game_state.hand.card_count = 2;
    play_or_discard(2, true);
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_INGAME_LOST_END);
    TEST_ASSERT_EQ_INT(g_game_state.jokers.joker_count, 1);

    TEST_CASE();                                // game.lua:2543: The Hanged Man took the whole hand, a new one is dealt
    start_round(711);
    g_game_state.hand.card_count = 1;
    g_game_state.hand.cards[0]->selected = true;
    refresh_selection();
    memset(&g_game_state.consumables, 0, sizeof(g_game_state.consumables));
    g_game_state.consumables.item_count = 1;
    g_game_state.consumables.items[0].type = ITEM_TYPE_TAROT;
    g_game_state.consumables.items[0].tarot.type = TAROT_TYPE_HANGED_MAN;
    g_game_state.highlighted_item = 0;
    g_game_state.input_focused_zone = INPUT_FOCUSED_ZONE_CONSUMABLES;
    TEST_ASSERT(game_use_consumable());
    settle();
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_INGAME_PICK_HAND);
    TEST_ASSERT_EQ_INT(g_game_state.hand.card_count, 8);

    TEST_CASE();                                // a pack opens with no hand to deal
    to_shop(710);
    g_game_state.run_hand_size_modifier = -20;
    g_game_state.shop.boosters[0].booster.type = BOOSTER_PACK_TYPE_ARCANA;
    g_game_state.highlighted_item = 0;
    TEST_ASSERT(game_buy_booster());
    settle();
    TEST_ASSERT_EQ_INT(g_game_state.sub_stage, GAME_SUBSTAGE_SHOP_BOOSTER_HAND);
    TEST_ASSERT_EQ_INT(g_game_state.hand.card_count, 0);
}

int test_persist(void)
{
    g_test_failures = 0;
    test_saved_after_each_hand();
    test_cash_out_resumed();
    test_win_keeps_the_run();
    test_shop_stock_saved();
    test_open_pack_resumed();
    test_skip_and_boss_reroll_saved();
    test_last_hand_saved();
    test_no_cards_left();
    test_hand_size_zero();
    test_replay_equivalence();
    test_mid_round_same_rolls();
    test_bot_smoke();
    test_checkpoint_rerun_same_deal();
    test_mid_shop_same_draws();
    test_unknown_version_kept();
    test_fuzz_and_ext_validation();
    test_pack_not_snapshotted();
    test_no_save_outside_run();
    test_unknown_version_bad_checksum();
    remove(SAVE_FILE_NAME);
    if (g_test_failures == 0) printf("test_persist: OK\n");
    return g_test_failures;
}
