// Replays the oracle's in-round golden files (golden_rolls/<site>.jsonl, one case per line) through the
// port's REAL code: game.c, automated_events.c, core/jokers.c, core/spectral.c, core/blinds.c.
// Per case: load `before`, press the button of `action`, let the events run, then compare
//   1. the key table: every seeded key the port touched, and how often (each key has its own state)
//   2. the outcome: hand, draw pile, jokers, consumables, targets, and money / chips / levels where a roll decides them.
// usage: replay FILE...   (exit 1 on any FAIL)

#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include "global.h"
#include "core/jokers.h"
#include "core/blinds.h"
#include "core/ljrng.h"
#include "core/pool_data.h"

extern int g_automated_event_stack_pos;

// --- JSON (same dialect as tests/parity/pools/replay.c) ---------------------------------------------

typedef struct Json { char type; char *key, *str; double num; struct Json *child, *next; } Json;

static char *g_text;
static Json g_nodes[20000];
static int g_node_count;
static jmp_buf g_bad_json;

static void skip_space(void) { while (*g_text && strchr(" \t\r\n", *g_text)) g_text++; }

static char *parse_string(void)
{
    char *s = ++g_text;
    while (*g_text && *g_text != '"') if (*g_text++ == '\\') longjmp(g_bad_json, 1);
    if (!*g_text) longjmp(g_bad_json, 1);
    *g_text++ = '\0';
    return s;
}

static Json *parse_value(void)
{
    if (g_node_count >= (int)(sizeof(g_nodes) / sizeof(g_nodes[0]))) longjmp(g_bad_json, 1);
    Json *v = &g_nodes[g_node_count++];
    memset(v, 0, sizeof(*v));
    skip_space();
    v->type = *g_text;
    if (*g_text == '{' || *g_text == '[')
    {
        char close = *g_text++ == '{' ? '}' : ']';
        Json **tail = &v->child;
        for (skip_space(); *g_text != close; skip_space())
        {
            char *key = NULL;
            if (close == '}')
            {
                if (*g_text != '"') longjmp(g_bad_json, 1);
                key = parse_string();
                skip_space();
                if (*g_text++ != ':') longjmp(g_bad_json, 1);
            }
            *tail = parse_value();
            (*tail)->key = key;
            tail = &(*tail)->next;
            skip_space();
            if (*g_text == ',') g_text++;
            else if (*g_text != close) longjmp(g_bad_json, 1);
        }
        g_text++;
    }
    else if (*g_text == '"') { v->type = 's'; v->str = parse_string(); }
    else if (strncmp(g_text, "true", 4) == 0 || strncmp(g_text, "null", 4) == 0) g_text += 4;
    else if (strncmp(g_text, "false", 5) == 0) g_text += 5;
    else
    {
        char *end;
        v->type = 'n';
        v->num = strtod(g_text, &end);
        if (end == g_text) longjmp(g_bad_json, 1);
        g_text = end;
    }
    return v;
}

static Json *get(const Json *v, const char *key)
{
    for (Json *c = v ? v->child : NULL; c; c = c->next) if (c->key && strcmp(c->key, key) == 0) return c;
    return NULL;
}
static const char *str(const Json *v, const char *key) { Json *c = get(v, key); return c && c->type == 's' ? c->str : ""; }
static int num(const Json *v, const char *key) { Json *c = get(v, key); return c ? (int)c->num : 0; }

// --- Failure text --------------------------------------------------------------------------------------

static char g_error[600];

static void fail(const char *fmt, ...)
{
    if (g_error[0]) return;         // keep the first divergence
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_error, sizeof(g_error), fmt, ap);
    va_end(ap);
}

// --- Names ----------------------------------------------------------------------------------------------

static int find(const char *const names[], int count, const char *s, int len)
{
    for (int i = 0; i < count; i++) if (names[i] && (int)strlen(names[i]) == len && strncmp(names[i], s, len) == 0) return i;
    return -1;
}
#define FIND(names, s, len) find(names, (int)(sizeof(names) / sizeof(names[0])), s, len)

static const char *const g_enh[] = { NULL, "m_bonus", "m_mult", "m_wild", "m_glass", "m_steel", "m_stone", "m_gold", "m_lucky" };
static const char *const g_ed[] = { NULL, "foil", "holo", "polychrome", "negative" };
static const char *const g_seal[] = { NULL, "Gold", "Red", "Blue", "Purple" };
static const char *const g_suit[] = { "Hearts", "Clubs", "Diamonds", "Spades" };
static const char *const g_rank[] = { "2", "3", "4", "5", "6", "7", "8", "9", "10", "Jack", "Queen", "King", "Ace" };
static const char *const g_hand[] = { NULL, "High Card", "Pair", "Two Pair", "Three of a Kind", "Straight", "Flush", "Full House",
    "Four of a Kind", "Straight Flush", "Five of a Kind", "Flush House", "Flush Five" };
static const char *const g_blind[GAME_BLIND_TYPE_COUNT] = { "bl_small", "bl_big", "bl_ox", "bl_hook", "bl_mouth", "bl_fish", "bl_club",
    "bl_manacle", "bl_tooth", "bl_wall", "bl_house", "bl_mark", "bl_final_bell", "bl_wheel", "bl_arm", "bl_psychic", "bl_goad",
    "bl_water", "bl_eye", "bl_plant", "bl_needle", "bl_head", "bl_final_leaf", "bl_final_vessel", "bl_window", "bl_serpent",
    "bl_pillar", "bl_flint", "bl_final_acorn", "bl_final_heart" };
static const int g_planet_of[PLANET_TYPE_COUNT] = { PLANET_TYPE_MERCURY, PLANET_TYPE_VENUS, PLANET_TYPE_EARTH, PLANET_TYPE_MARS,
    PLANET_TYPE_JUPITER, PLANET_TYPE_SATURN, PLANET_TYPE_URANUS, PLANET_TYPE_NEPTUNE, PLANET_TYPE_PLUTO, PLANET_TYPE_PLANET_X,
    PLANET_TYPE_CERES, PLANET_TYPE_ERIS };

typedef struct
{
    int id, len;                    // len: length of the name part
    const char *name;
    int rank, suit, enhancement, edition, seal;
    bool eternal, debuff, flipped, forced;
    bool matched;
} Item;

static Item parse_item(const char *s)
{
    Item it;
    memset(&it, 0, sizeof(it));
    char *end;
    it.id = (int)strtol(s, &end, 10);
    it.name = *end == ':' ? end + 1 : s;
    it.len = (int)strcspn(it.name, "+");
    if (it.len == 3 && it.name[1] == '_')
    {
        it.suit = (int)(strchr("HCDS", it.name[0]) - "HCDS");
        it.rank = (int)(strchr("23456789TJQKA", it.name[2]) - "23456789TJQKA");
    }
    for (const char *t = it.name + it.len; *t == '+';)
    {
        int len = (int)strcspn(++t, "+"), k;
        if ((k = FIND(g_enh, t, len)) >= 0) it.enhancement = k;
        else if ((k = FIND(g_ed, t, len)) >= 0) it.edition = k;
        else if ((k = FIND(g_seal, t, len)) >= 0) it.seal = k;
        else if (strncmp(t, "eternal", len) == 0) it.eternal = true;
        else if (strncmp(t, "debuff", len) == 0) it.debuff = true;
        else if (strncmp(t, "flipped", len) == 0) it.flipped = true;
        else if (strncmp(t, "forced", len) == 0) it.forced = true;
        else fail("unknown card modifier in %s", s);
        t += len;
    }
    return it;
}

static int center_of(const char *name, int len)
{
    for (int i = 0; i < BC_COUNT; i++)
        if ((int)strlen(bala_centers[i].key) == len && strncmp(bala_centers[i].key, name, len) == 0) return i;
    fail("unknown center %.*s", len, name);
    return 0;
}

static struct ConsumableItem make_consumable(const Item *it)
{
    struct ConsumableItem c;
    memset(&c, 0, sizeof(c));
    int bc = center_of(it->name, it->len);
    if (bc >= BC_C_FAMILIAR)
    {
        c.type = ITEM_TYPE_SPECTRAL;
        c.spectral.type = bc - BC_C_FAMILIAR;
        c.spectral.edition = it->edition;
    }
    else if (bc >= BC_C_MERCURY)
    {
        c.type = ITEM_TYPE_PLANET;
        game_init_planet(&c.planet, g_planet_of[bc - BC_C_MERCURY], it->edition);
    }
    else
    {
        c.type = ITEM_TYPE_TAROT;
        game_init_tarot(&c.tarot, bc - BC_C_FOOL, it->edition);
    }
    return c;
}

static void consumable_text(const struct ConsumableItem *c, char *out, size_t size)
{
    int bc = 0, edition = 0;
    if (c->type == ITEM_TYPE_SPECTRAL) { bc = BC_C_FAMILIAR + c->spectral.type; edition = c->spectral.edition; }
    if (c->type == ITEM_TYPE_TAROT) { bc = BC_C_FOOL + c->tarot.type; edition = c->tarot.edition; }
    if (c->type == ITEM_TYPE_PLANET)
    {
        for (int i = 0; i < PLANET_TYPE_COUNT; i++) if (g_planet_of[i] == c->planet.type) bc = BC_C_MERCURY + i;
        edition = c->planet.edition;
    }
    snprintf(out, size, "%s%s%s", bala_centers[bc].key, edition ? "+" : "", edition ? g_ed[edition] : "");
}

static void card_text(const struct Card *c, char *out, size_t size)
{
    snprintf(out, size, "%c_%c%s%s%s%s%s%s%s%s%s", "HCDS"[c->suit], "23456789TJQKA"[c->rank],
             c->enhancement ? "+" : "", c->enhancement ? g_enh[c->enhancement] : "", c->edition ? "+" : "", c->edition ? g_ed[c->edition] : "",
             c->seal ? "+" : "", c->seal ? g_seal[c->seal] : "", c->debuffed ? "+debuff" : "", c->face_down ? "+flipped" : "",
             c->forced_selection ? "+forced" : "");
}

// --- Loading `before` -------------------------------------------------------------------------------------

static int g_ids[MAX_CARDS];        // sort_id of all_cards.cards[i]
static int g_id_count;

static struct Card *card_by_id(int id)
{
    for (int i = 0; i < g_id_count; i++) if (g_ids[i] == id) return &g_game_state.all_cards.cards[i];
    return NULL;
}

static int id_of(const struct Card *card)
{
    int i = (int)(card - g_game_state.all_cards.cards);
    return i < g_id_count ? g_ids[i] : 0;      // 0: created by the action
}

static void add_ref(struct CardReferences *refs, struct Card *card) { refs->cards[refs->card_count++] = card; }

static void load_cards(const Json *before)
{
    static const char *const areas[] = { "hand", "deck", "discard", "play" };
    static Item items[MAX_CARDS];
    int count = 0;
    for (int a = 0; a < 4; a++)
        for (const Json *c = get(before, areas[a]) ? get(before, areas[a])->child : NULL; c; c = c->next) items[count++] = parse_item(c->str);
    for (int i = 1; i < count; i++)            // creation order = all_cards order
    {
        Item it = items[i];
        int j = i;
        for (; j > 0 && items[j - 1].id > it.id; j--) items[j] = items[j - 1];
        items[j] = it;
    }
    g_game_state.all_cards.card_count = (uint16_t)count;
    g_id_count = count;
    g_game_state.full_deck.card_count = g_game_state.current_deck.card_count = 0;
    g_game_state.hand.card_count = g_game_state.played_hand.card_count = 0;
    for (int i = 0; i < count; i++)
    {
        struct Card *c = &g_game_state.all_cards.cards[i];
        memset(c, 0, sizeof(*c));
        g_ids[i] = items[i].id;
        c->rank = (uint8_t)items[i].rank;
        c->suit = (uint8_t)items[i].suit;
        c->enhancement = (uint8_t)items[i].enhancement;
        c->edition = (uint8_t)items[i].edition;
        c->seal = (uint8_t)items[i].seal;
        c->debuffed = items[i].debuff;
        c->face_down = items[i].flipped;
        c->forced_selection = c->selected = items[i].forced;
        game_init_draw_object(&c->draw);
        add_ref(&g_game_state.full_deck, c);
    }
    for (int a = 0; a < 2; a++)
        for (const Json *c = get(before, areas[a]) ? get(before, areas[a])->child : NULL; c; c = c->next)
            add_ref(a == 0 ? &g_game_state.hand : &g_game_state.current_deck, card_by_id(atoi(c->str)));
}

static int g_joker_ids[MAX_JOKERS];

static void load_state(const Json *root, const Json *before)
{
    struct GameState *s = &g_game_state;
    memset(&g_settings, 0, sizeof(g_settings));
    snprintf(g_settings.seed, sizeof(g_settings.seed), "%s", str(root, "seed"));
    g_settings.hand_size = 8;
    g_settings.hands = 4;
    g_settings.discards = 4;
    g_settings.wealth = 4;
    g_settings.joker_slots = 5;
    g_settings.consumable_slots = 2;
    g_settings.shop_item_slots = 2;
    g_settings.shop_booster_slots = 2;
    g_settings.speed = 4;
    game_init_logic();
    automated_event_clear();
    event_init();

    load_cards(before);
    s->ante = num(before, "ante");
    s->base_hand_size = num(before, "hand_size");
    s->wealth = num(before, "dollars");
    s->current_hands = num(before, "hands_left");
    s->current_discards = num(before, "discards_left");
    s->hands_played_in_round = num(before, "hands_played");
    s->discards_used_in_round = num(before, "discards_used");
    s->score = -1e12;               // the blind (1e9 in the golden files) is out of reach
    s->active_tag_count = 0;

    const char *blind = str(before, "blind");
    s->stage = strcmp(str(before, "state"), "SHOP") == 0 ? GAME_STAGE_SHOP :
               strcmp(blind, "none") == 0 ? GAME_STAGE_BLINDS : GAME_STAGE_INGAME;
    s->sub_stage = 0;
    s->first_hand_drawn = s->stage == GAME_STAGE_INGAME;
    if (strcmp(blind, "none") == 0) blind = str(get(root, "action"), "blind");
    int type = blind[0] ? FIND(g_blind, blind, (int)strlen(blind)) : GAME_BLIND_SMALL;
    if (type < 0) { fail("unknown blind %s", blind); return; }
    s->blind = MIN(type, 2);
    if (type >= 2) s->current_blinds[2] = g_blind_types[type];
    s->blind_state.chip_target_mult = 1.0;

    s->consumables.item_count = 0;
    int negative = 0;
    for (const Json *c = get(before, "consumables")->child; c; c = c->next)
    {
        Item it = parse_item(c->str);
        negative += it.edition == CARD_EDITION_NEGATIVE;
        s->consumables.items[s->consumables.item_count++] = make_consumable(&it);
    }
    s->consumable_slots = num(before, "consumable_slots") - negative;   // the game's limit includes Negative cards

    s->jokers.joker_count = 0;
    s->jokers.negative_count = 0;
    const Json *states = get(before, "joker_state");
    for (const Json *c = get(before, "jokers")->child; c; c = c->next)
    {
        Item it = parse_item(c->str);
        struct Joker j;
        memset(&j, 0, sizeof(j));
        j.type = (uint8_t)(center_of(it.name, it.len) - BC_J_JOKER);
        j.edition = (uint8_t)it.edition;
        j.eternal = it.eternal;
        g_joker_ids[s->jokers.joker_count] = it.id;
        game_add_joker(&j);
        struct Joker *added = &s->jokers.jokers[s->jokers.joker_count - 1];
        added->debuffed = it.debuff;
        added->face_down = it.flipped;
        char id[16];
        snprintf(id, sizeof(id), "%d", it.id);
        const char *to_do = str(get(states, id), "to_do");
        if (to_do[0]) added->param1 = FIND(g_hand, to_do, (int)strlen(to_do));
        if (get(get(states, id), "invis_rounds")) added->param1 = INVISIBLE_JOKER_ROUNDS;
    }
    s->joker_slots = num(before, "joker_slots") - s->jokers.negative_count;

    double edition_rate = get(get(before, "rates"), "edition")->num;
    s->vouchers_owned[VOUCHER_HONE] = edition_rate >= 2;
    s->vouchers_owned[VOUCHER_GLOW_UP] = edition_rate >= 4;
    for (const Json *h = get(before, "played")->child; h; h = h->next)
        s->stats.poker_hands_played[FIND(g_hand, h->key, (int)strlen(h->key))] = (int)h->num;
    for (const Json *h = get(before, "visible_hands")->child; h; h = h->next)
    {
        if (strcmp(h->str, "Flush House") == 0) s->flush_house_enabled = true;
        if (strcmp(h->str, "Flush Five") == 0) s->flush_five_enabled = true;
        if (strcmp(h->str, "Five of a Kind") == 0) s->five_of_a_kind_enabled = true;
    }

    const char *last = str(before, "last_tarot_planet");
    if (last[0] == 'c')
    {
        Item it = { .name = last, .len = (int)strlen(last) };
        struct ConsumableItem c = make_consumable(&it);
        s->last_used_consumable_item_type = c.type;
        s->last_used_consumable_tarot_planet_type = c.type == ITEM_TYPE_TAROT ? c.tarot.type : c.planet.type;
    }

    memset(&s->shop, 0, sizeof(s->shop));
    for (const Json *c = get(before, "shop_jokers") ? get(before, "shop_jokers")->child : NULL; c; c = c->next)
    {
        Item it = parse_item(c->str);
        struct Item *item = &s->shop.items[s->shop.total_items++];
        item->available = true;
        if (it.name[0] == 'j')
        {
            item->type = ITEM_TYPE_JOKER;
            item->info.joker.type = (uint8_t)(center_of(it.name, it.len) - BC_J_JOKER);
        }
        else
        {
            struct ConsumableItem ci = make_consumable(&it);
            item->type = ci.type;
            if (ci.type == ITEM_TYPE_TAROT) item->info.tarot = ci.tarot;
            else if (ci.type == ITEM_TYPE_PLANET) item->info.planet = ci.planet;
            else item->info.spectral = ci.spectral;
        }
        s->shop.item_count++;
    }

    const char *idol = str(before, "idol"), *rank = strchr(idol, '_');
    g_joker_round_targets.idol_suit = (uint8_t)FIND(g_suit, idol, (int)(rank - idol));
    g_joker_round_targets.idol_rank = (uint8_t)FIND(g_rank, rank + 1, (int)strlen(rank + 1));
    g_joker_round_targets.mail_rank = (uint8_t)FIND(g_rank, str(before, "mail"), (int)strlen(str(before, "mail")));
    g_joker_round_targets.ancient_suit = (uint8_t)FIND(g_suit, str(before, "ancient"), (int)strlen(str(before, "ancient")));
    g_joker_round_targets.castle_suit = (uint8_t)FIND(g_suit, str(before, "castle"), (int)strlen(str(before, "castle")));

    pr_set_seed(str(root, "seed"));
    for (const Json *k = get(root, "key_state")->child; k; k = k->next) pr_key_set(k->key, k->num);
}

// --- Actions ------------------------------------------------------------------------------------------------

// Keys of the flow track (run start, deck shuffle, shop, packs, tags, boss, voucher): not replayed here
static bool foreign_key(const char *k)
{
    static const char *const prefix[] = { "nr", "cashout", "Voucher", "flipped_card", "soul_", "stdset", "frontsta", "standard_edition",
        "stdseal", "Enhancedsta", "omen_globe", "Tarotar", "Planetpl", "Spectralspe", "Spectralar", "Joker1buf", "Joker2buf", "Joker3buf", "rarity1buf", "edibuf" };
    for (size_t i = 0; i < sizeof(prefix) / sizeof(prefix[0]); i++) if (strncmp(k, prefix[i], strlen(prefix[i])) == 0) return true;
    return false;
}

static void select_cards(const Json *ids)
{
    // a card forced by Cerulean Bell is highlighted already and takes one of the 5 places
    struct Card *cards[5];
    int scoring[5], count = 0, scoring_count = 0;
    for (int i = 0; i < g_game_state.hand.card_count; i++) count += g_game_state.hand.cards[i]->selected;
    for (; ids && count < 5; ids = ids->next)
    {
        struct Card *card = card_by_id((int)ids->num);
        if (!card->selected) count++;
        card->selected = true;
    }
    count = 0;
    for (int i = 0; i < g_game_state.hand.card_count; i++)
        if (g_game_state.hand.cards[i]->selected && count < 5) cards[count++] = g_game_state.hand.cards[i];
    g_game_state.selected_cards_count = count;
    if (count == 0) return;
    int hand = g_game_state.current_poker_hand = game_get_selected_poker_hand(cards, count, scoring, &scoring_count);
    g_game_state.current_base_chips = g_game_state.poker_hand_base_chips[hand];
    g_game_state.current_base_mult = g_game_state.poker_hand_base_mult[hand];
}

static void settle(bool (*stop)(void))
{
    for (int i = 0; g_automated_event_stack_pos >= 0; i++)
    {
        if (i > 200000) { fail("the events never end"); return; }
        automated_event_run();
        event_run();
        if (stop && stop()) return;
    }
}

static bool round_started(void) { return g_game_state.stage == GAME_STAGE_INGAME; }
static bool pack_opened(void) { return g_game_state.stage == GAME_STAGE_SHOP && g_game_state.sub_stage != GAME_SUBSTAGE_SHOP_MAIN; }

// The deck shuffle of the round start is the flow track's: do it here, so the right cards are drawn
static void shuffle_like_the_game(void)
{
    char key[16];
    snprintf(key, sizeof(key), "nr%d", g_game_state.ante);
    double val;
    const char *k;
    for (int i = 0; i < pr_key_count(); i++) if (pr_key_at(i, &k, &val) && strcmp(k, key) == 0) return;     // game.c does it itself
    static struct Card *cards[MAX_CARDS];
    static int order[MAX_CARDS];
    int count = joker_sorted_cards(&g_game_state.full_deck, false, cards);
    for (int i = 0; i < count; i++) order[i] = i;
    pseudoshuffle_int(order, count, pseudoseed(key));
    for (int i = 0; i < count; i++) g_game_state.current_deck.cards[i] = cards[order[i]];
    g_game_state.current_deck.card_count = (uint16_t)count;
}

static void do_action(const Json *root, const Json *action)
{
    struct GameState *s = &g_game_state;
    const char *type = str(action, "type");
    if (strcmp(type, "play") == 0 || strcmp(type, "win") == 0)
    {
        if (type[0] == 'p') select_cards(get(action, "cards")->child);
        else
        {
            s->score = 1e12;
            for (int i = 0; i < 5; i++) s->hand.cards[i]->selected = true;
            select_cards(NULL);
        }
        s->current_hands--;
        automated_event_set(AUTOMATED_EVENT_SCORE, 0);
        settle(NULL);
    }
    else if (strcmp(type, "discard") == 0)
    {
        select_cards(get(action, "cards")->child);
        game_discard_selected_cards();
        settle(NULL);
    }
    else if (strcmp(type, "use") == 0)
    {
        select_cards(get(action, "cards")->child);
        int i = 0;
        for (const Json *c = get(get(root, "before"), "consumables")->child; c && strcmp(c->str, str(action, "consumable")) != 0; c = c->next) i++;
        s->input_focused_zone = INPUT_FOCUSED_ZONE_CONSUMABLES;
        s->highlighted_item = i;
        automated_event_set(AUTOMATED_EVENT_USE_TAROT, 0);
        settle(NULL);
    }
    else if (strcmp(type, "sell") == 0)
    {
        s->input_focused_zone = INPUT_FOCUSED_ZONE_JOKERS;
        int id = atoi(str(action, "joker"));
        for (s->highlighted_item = 0; g_joker_ids[s->highlighted_item] != id;) s->highlighted_item++;
        automated_event_set(AUTOMATED_EVENT_SELL_JOKER, 0);
        settle(NULL);
    }
    else if (strcmp(type, "select_blind") == 0)
    {
        automated_event_set(AUTOMATED_EVENT_SELECT_BLIND, 0);
        settle(round_started);
        shuffle_like_the_game();
        settle(NULL);
    }
    else if (strcmp(type, "open_pack") == 0)
    {
        // the pack itself is the flow track's: put the game's cards in it before Hallucination creates its Tarot
        s->highlighted_item = num(action, "slot") - 1;
        for (const Json *b = get(get(root, "before"), "shop_boosters")->child; b; b = b->next)
        {
            int t = strstr(b->str, "arcana") ? BOOSTER_PACK_TYPE_ARCANA : strstr(b->str, "celestial") ? BOOSTER_PACK_TYPE_CELESTIAL :
                    strstr(b->str, "standard") ? BOOSTER_PACK_TYPE_STANDARD : strstr(b->str, "buffoon") ? BOOSTER_PACK_TYPE_BUFFOON : BOOSTER_PACK_TYPE_SPECTRAL;
            s->shop.boosters[s->shop.total_boosters].available = true;
            s->shop.boosters[s->shop.total_boosters].booster.type = t;
            s->shop.boosters[s->shop.total_boosters++].booster.size =
                strstr(b->str, "mega") ? BOOSTER_PACK_SIZE_MEGA : strstr(b->str, "jumbo") ? BOOSTER_PACK_SIZE_JUMBO : BOOSTER_PACK_SIZE_NORMAL;
            s->shop.booster_count++;
        }
        automated_event_set(AUTOMATED_EVENT_OPEN_BOOSTER, 1, 0);
        settle(pack_opened);
        s->shop.booster_total_items = s->shop.booster_item_count = 0;
        for (const Json *c = get(get(root, "after"), "pack") ? get(get(root, "after"), "pack")->child : NULL; c; c = c->next)
        {
            Item it = parse_item(c->str);
            if (it.name[0] != 'c' || it.name[1] != '_') continue;       // only consumables can block a Tarot
            struct ConsumableItem ci = make_consumable(&it);
            struct Item *item = &s->shop.booster_items[s->shop.booster_total_items++];
            item->available = true;
            item->type = ci.type;
            if (ci.type == ITEM_TYPE_TAROT) item->info.tarot = ci.tarot;
            else if (ci.type == ITEM_TYPE_PLANET) item->info.planet = ci.planet;
            else item->info.spectral = ci.spectral;
        }
        settle(NULL);
    }
    else if (strcmp(type, "leave_shop") == 0)
    {
        for (int i = 0; i < s->jokers.joker_count; i++)
            if (game_util_get_joker_type(i) == JOKER_TYPE_PARKEO) joker_perkeo_duplicate_consumable(&s->consumables);
    }
    else if (strcmp(type, "add_joker") == 0)
    {
        struct Joker j;
        memset(&j, 0, sizeof(j));
        const char *name = str(action, "joker");
        j.type = (uint8_t)(center_of(name, (int)strlen(name)) - BC_J_JOKER);
        j.param1 = joker_draw_to_do(s, GAME_POKER_HAND_NONE);
        game_add_joker(&j);
        s->jokers.jokers[s->jokers.joker_count - 1].param1 = j.param1;
    }
    else fail("no replay for action %s", type);
}

// --- Comparing --------------------------------------------------------------------------------------------------

typedef struct { char key[64]; double val; int rolls; bool seen; } Key;
static Key g_keys[128];
static int g_key_count;
static long g_rolls;

static Key *key_of(const char *k)
{
    for (int i = 0; i < g_key_count; i++) if (strcmp(g_keys[i].key, k) == 0) return &g_keys[i];
    if (g_key_count == (int)(sizeof(g_keys) / sizeof(g_keys[0]))) { fail("too many keys"); return &g_keys[0]; }
    Key *key = &g_keys[g_key_count++];
    memset(key, 0, sizeof(*key));
    snprintf(key->key, sizeof(key->key), "%s", k);
    return key;
}

// Walks the golden `rng` list with the RNG alone: checks every seed and result, and remembers the end state of every key.
static void expect_keys(const Json *root)
{
    g_key_count = 0;
    pr_set_seed(str(root, "seed"));
    for (const Json *k = get(root, "key_state")->child; k; k = k->next) pr_key_set(k->key, k->num);
    for (const Json *r = get(root, "rng")->child; r; r = r->next)
    {
        const char *k = str(r, "k"), *op = str(r, "op");
        if (foreign_key(k)) continue;
        Key *key = key_of(k);
        double seed = pseudoseed(k);
        key->rolls++;
        g_rolls++;
        if (fabs(seed - get(r, "s")->num) > 1e-13) fail("%s roll %d: seed %.17g, golden %.17g", k, key->rolls, seed, get(r, "s")->num);
        if (strcmp(op, "random") == 0 && get(r, "min"))
        {
            int got = pseudorandom_s_int(seed, num(r, "min"), num(r, "max"));
            if (got != num(r, "r")) fail("%s roll %d: %d, golden %d", k, key->rolls, got, num(r, "r"));
        }
        else if (strcmp(op, "random") == 0)
        {
            double got = pseudorandom_s(seed);
            if (fabs(got - get(r, "r")->num) > 1e-13) fail("%s roll %d: %.17g, golden %.17g", k, key->rolls, got, get(r, "r")->num);
        }
        else if (strcmp(op, "element") == 0)
        {
            int got = pseudorandom_s_int(seed, 1, num(r, "n"));
            if (got != num(r, "p")) fail("%s roll %d: element %d, golden %d", k, key->rolls, got, num(r, "p"));
        }
    }
    const char *k;
    double val;
    for (int i = 0; i < pr_key_count(); i++) if (pr_key_at(i, &k, &val) && !foreign_key(k)) key_of(k)->val = val;
}

static void compare_keys(void)
{
    const char *k;
    double val;
    for (int i = 0; i < pr_key_count(); i++)
    {
        if (!pr_key_at(i, &k, &val) || foreign_key(k)) continue;
        Key *want = NULL;
        for (int j = 0; j < g_key_count; j++) if (strcmp(g_keys[j].key, k) == 0) want = &g_keys[j];
        if (!want) fail("the port rolled %s, the game does not", k);
        else
        {
            want->seen = true;
            if (want->val != val) fail("%s: not the game's %d roll(s)", k, want->rolls);
        }
    }
    for (int j = 0; j < g_key_count; j++) if (!g_keys[j].seen) fail("the game rolled %s %d time(s), the port never", g_keys[j].key, g_keys[j].rolls);
}

static bool same_card(const Item *w, const struct Card *c)
{
    int id = id_of(c);
    return (id != 0 ? id == w->id : card_by_id(w->id) == NULL) && w->rank == c->rank && w->suit == c->suit && w->enhancement == c->enhancement &&
           w->edition == c->edition && w->seal == c->seal && w->debuff == c->debuffed && w->flipped == c->face_down &&
           w->forced == c->forced_selection;
}

static void compare_cards(const char *area, const Json *want, const struct CardReferences *got, bool ordered)
{
    static Item items[MAX_CARDS];
    int count = 0;
    for (const Json *c = want ? want->child : NULL; c; c = c->next) items[count++] = parse_item(c->str);
    if (count != got->card_count) { fail("%s: %d cards, game %d", area, got->card_count, count); return; }
    for (int i = 0; i < count; i++)
    {
        int j = i;
        if (!ordered) for (j = 0; j < count && (items[j].matched || !same_card(&items[j], got->cards[i])); j++) {}
        if (j == count || !same_card(&items[j], got->cards[i]))
        {
            char text[96];
            card_text(got->cards[i], text, sizeof(text));
            fail("%s: port has %d:%s%s%s", area, id_of(got->cards[i]), text, ordered ? ", game " : ", which the game has not", ordered ? items[i].name : "");
            return;
        }
        items[j].matched = true;
    }
}

// The value of `field` after the action: `after` lists changes only
static const Json *after_field(const Json *root, const char *field)
{
    const Json *a = get(get(root, "after"), field);
    return a ? a : get(get(root, "before"), field);
}

static int count_effects(const Json *root, const char *joker)
{
    int n = 0;
    for (const Json *e = get(root, "effects")->child; e; e = e->next)
    {
        const char *by = strchr(str(e, "by"), ':');
        if (by && strcmp(by + 1, joker) == 0) n++;
    }
    return n;
}

static void compare_outcome(const Json *root)
{
    struct GameState *s = &g_game_state;
    const char *type = str(get(root, "action"), "type"), *site = str(root, "site");
    if (strcmp(type, "win") != 0 && strcmp(type, "open_pack") != 0 && strcmp(type, "leave_shop") != 0)   // reshuffled / not dealt
    {
        compare_cards("hand", after_field(root, "hand"), &s->hand, false);
        compare_cards("draw pile", after_field(root, "deck"), &s->current_deck, true);
    }

    const Json *j = after_field(root, "jokers")->child;
    const Json *states = after_field(root, "joker_state");
    for (int i = 0; i < s->jokers.joker_count || j; i++, j = j->next)
    {
        char got[96] = "nothing";
        const struct Joker *p = &s->jokers.jokers[i];
        if (i < s->jokers.joker_count)
            snprintf(got, sizeof(got), "%s%s%s%s%s%s", bala_centers[BC_J_JOKER + p->type].key, p->edition ? "+" : "", p->edition ? g_ed[p->edition] : "",
                     p->eternal ? "+eternal" : "", p->debuffed ? "+debuff" : "", p->face_down ? "+flipped" : "");
        if (!j || strcmp(strchr(j->str, ':') + 1, got) != 0) { fail("joker %d: port %s, game %s", i + 1, got, j ? j->str : "nothing"); return; }
        char id[16];
        snprintf(id, sizeof(id), "%d", atoi(j->str));
        const char *to_do = str(get(states, id), "to_do");
        if (to_do[0] && strcmp(to_do, g_hand[p->param1]) != 0) fail("To Do List: port %s, game %s", g_hand[p->param1], to_do);
    }

    const Json *c = after_field(root, "consumables")->child;
    for (int i = 0; i < s->consumables.item_count || c; i++, c = c->next)
    {
        char got[64] = "nothing";
        if (i < s->consumables.item_count) consumable_text(&s->consumables.items[i], got, sizeof(got));
        if (!c || strcmp(strchr(c->str, ':') + 1, got) != 0) { fail("consumable %d: port %s, game %s", i + 1, got, c ? c->str : "nothing"); return; }
    }

    char idol[24];
    const struct JokerRoundTargets *t = &g_joker_round_targets;
    snprintf(idol, sizeof(idol), "%s_%s", g_suit[t->idol_suit], g_rank[t->idol_rank]);
    if (strcmp(idol, after_field(root, "idol")->str) != 0) fail("Idol: port %s, game %s", idol, after_field(root, "idol")->str);
    if (strcmp(g_rank[t->mail_rank], after_field(root, "mail")->str) != 0) fail("Mail: port %s, game %s", g_rank[t->mail_rank], after_field(root, "mail")->str);
    if (strcmp(g_suit[t->ancient_suit], after_field(root, "ancient")->str) != 0) fail("Ancient: port %s, game %s", g_suit[t->ancient_suit], after_field(root, "ancient")->str);
    if (strcmp(g_suit[t->castle_suit], after_field(root, "castle")->str) != 0) fail("Castle: port %s, game %s", g_suit[t->castle_suit], after_field(root, "castle")->str);

    // money and chips, only where a roll decides them (other numbers may be 1.0.1f balance)
    if (strncmp(site, "lucky", 5) == 0 || strcmp(site, "business") == 0 || strcmp(site, "parking") == 0 || strcmp(site, "combo") == 0)
        if (s->wealth != (int)after_field(root, "dollars")->num) fail("money: port %d, game %d", s->wealth, (int)after_field(root, "dollars")->num);
    if (strcmp(type, "play") == 0 && (strncmp(site, "lucky", 5) == 0 || strcmp(site, "misprint") == 0 || strcmp(site, "bloodstone") == 0 || strcmp(site, "space") == 0))
    {
        // Bloodstone pays X1.5 (1.0.1f) in the port and X2 in 1.0.0n: scale, so the number of hits still shows
        double want = after_field(root, "chips")->num * pow(0.75, count_effects(root, "j_bloodstone")), got = s->score + 1e12;
        if (fabs(got - want) > 1.0) fail("chips: port %g, game %g", got, want);
    }
    for (int h = 1; h < GAME_POKER_HAND_COUNT; h++)
    {
        const Json *l = get(after_field(root, "levels"), g_hand[h]);
        if (s->poker_hand_level[h] - 1 != (l ? (int)l->num - 1 : 0) ) fail("%s: port level %d, game %d", g_hand[h], s->poker_hand_level[h], l ? (int)l->num : 1);
    }
}

// --- Main -----------------------------------------------------------------------------------------------------------

// Golden cases the port cannot do: listed, never hidden.
static const char *known_gap(const char *name)
{
    if (strcmp(name, "collection_page_rolls_too") == 0) return "the port's collection does not create jokers";
    return NULL;
}

static bool flow_site(const char *site)
{
    static const char *const sites[] = { "cash_out", "flipped_card", "illusion", "leave_shop", "overstock", "pack_", "reroll", "round_start",
        "start_run", "tag_" };
    for (size_t i = 0; i < sizeof(sites) / sizeof(sites[0]); i++) if (strncmp(site, sites[i], strlen(sites[i])) == 0) return true;
    return false;
}

// One golden line. The first divergence, if any, is left in g_error.
static void replay_case(char *line, char name[64], char branch[32])
{
    g_node_count = 0;
    g_text = line;
    g_error[0] = '\0';
    strcpy(name, "bad json");
    branch[0] = '\0';
    if (setjmp(g_bad_json)) { fail("bad JSON"); return; }

    const Json *root = parse_value();
    snprintf(name, 64, "%s", str(root, "case"));
    snprintf(branch, 32, "%s", str(root, "branch"));
    expect_keys(root);
    if (known_gap(name) || g_error[0]) return;
    load_state(root, get(root, "before"));
    if (g_error[0]) return;
    do_action(root, get(root, "action"));
    compare_keys();
    compare_outcome(root);
}

int main(int argc, char **argv)
{
    static char line[400000];
    static struct { char name[64], branches[96]; int pass, fail, gap; } rows[64];
    int passed = 0, failed = 0, gaps = 0, skipped = 0;

    for (int a = 1; a < argc; a++)
    {
        const char *base = strrchr(argv[a], '/') ? strrchr(argv[a], '/') + 1 : argv[a];
        char site[64];
        snprintf(site, sizeof(site), "%.*s", (int)strcspn(base, "."), base);
        if (flow_site(site)) { skipped++; continue; }
        FILE *f = fopen(argv[a], "rb");
        if (!f) { fprintf(stderr, "cannot open %s\n", argv[a]); return 2; }
        int row_count = 0, line_no = 0;
        memset(rows, 0, sizeof(rows));
        while (fgets(line, sizeof(line), f))
        {
            line_no++;
            char name[64], branch[32];
            replay_case(line, name, branch);
            int r = 0;
            while (r < row_count && strcmp(rows[r].name, name) != 0) r++;
            if (r == row_count) { row_count++; snprintf(rows[r].name, sizeof(rows[r].name), "%s", name); }
            if (branch[0] && !strstr(rows[r].branches, branch) && strlen(rows[r].branches) + strlen(branch) + 2 < sizeof(rows[r].branches))
            {
                if (rows[r].branches[0]) strcat(rows[r].branches, "/");
                strcat(rows[r].branches, branch);
            }
            if (g_error[0]) { rows[r].fail++; printf("     %s:%d %s\n", base, line_no, g_error); }
            else if (known_gap(name)) rows[r].gap++;
            else rows[r].pass++;
        }
        fclose(f);
        if (line_no == 0) { printf("FAIL %s: no cases\n", site); failed++; }
        for (int r = 0; r < row_count; r++)
        {
            const char *gap = known_gap(rows[r].name);
            printf("%s %-16s %-24s %2d/%-2d %s%s%s\n", rows[r].fail ? "FAIL" : gap ? "GAP " : "PASS", site, rows[r].name, rows[r].pass,
                   rows[r].pass + rows[r].fail + rows[r].gap, rows[r].branches, gap ? "  " : "", gap ? gap : "");
            passed += rows[r].pass;
            failed += rows[r].fail;
            gaps += rows[r].gap;
        }
    }
    printf("rolls: %d cases passed, %d failed, %d known gaps, %ld golden rolls checked, %d files left to the flow track\n",
           passed, failed, gaps, g_rolls, skipped);
    return failed || passed == 0 ? 1 : 0;
}
