// Replays the oracle's golden files (.jsonl, one event per line) through core/balapool.
// Each event is checked twice: every pseudoseed call (key and value, in order), and the
// cards, tags, bosses and vouchers it produced. Orbital Tag and To Do List hands are compared with
// hands.tsv: LuaJIT's pairs() order makes the golden files useless there, so hands_dll.py asks the game's DLL.
// usage: replay TRACE_TMP FILE...   (prints one PASS/FAIL line per file; exit 1 on any FAIL)

#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "core/balapool.h"
#include "core/ljrng.h"

// --- JSON -----------------------------------------------------------------

typedef struct Json
{
    char type;              // { [ s n t f 0
    char *key, *str;
    double num;
    struct Json *child, *next;
} Json;

static char *g_text;        // cursor; strings are cut in place
static Json g_nodes[200000];
static int g_node_count;
static jmp_buf g_bad_json;

static void die(const char *what) { fprintf(stderr, "replay: %s\n", what); exit(2); }

static void skip_space(void) { while (*g_text && strchr(" \t\r\n", *g_text)) g_text++; }

static char *parse_string(void)
{
    char *s = ++g_text;
    while (*g_text && *g_text != '"')
    {
        if (*g_text == '\\') longjmp(g_bad_json, 1);
        g_text++;
    }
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
        skip_space();
        while (*g_text != close)
        {
            char *key = NULL;
            if (close == '}')
            {
                skip_space();
                if (*g_text != '"') longjmp(g_bad_json, 1);
                key = parse_string();
                skip_space();
                if (*g_text++ != ':') longjmp(g_bad_json, 1);
            }
            Json *item = parse_value();
            item->key = key;
            *tail = item;
            tail = &item->next;
            skip_space();
            if (*g_text == ',') g_text++;
            else if (*g_text != close) longjmp(g_bad_json, 1);
        }
        g_text++;
    }
    else if (*g_text == '"')
    {
        v->type = 's';
        v->str = parse_string();
    }
    else if (strncmp(g_text, "true", 4) == 0) g_text += 4;
    else if (strncmp(g_text, "null", 4) == 0) g_text += 4;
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
    for (Json *c = v ? v->child : NULL; c; c = c->next)
        if (c->key && strcmp(c->key, key) == 0) return c;
    return NULL;
}

static const char *str(const Json *v, const char *key)
{
    Json *c = get(v, key);
    return c && c->type == 's' ? c->str : "";
}

static int num(const Json *v, const char *key)
{
    Json *c = get(v, key);
    return c ? (int)c->num : 0;
}

// --- Checks ---------------------------------------------------------------

static BalaState g_st;
static FILE *g_trace;
static char g_error[512];
static char g_where[128];
static long g_calls, g_cards, g_foreign;

static void fail(const char *fmt, ...)
{
    if (g_error[0]) return;         // keep the first divergence
    int n = snprintf(g_error, sizeof(g_error), "%s: ", g_where);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_error + n, sizeof(g_error) - n, fmt, ap);
    va_end(ap);
}

static void expect_str(const char *what, const char *want, const char *got)
{
    if (strcmp(want, got) != 0) fail("%s: golden '%s', port '%s'", what, want, got);
}

// Rolls made by blinds and jokers while a hand is played. They are not part of balapool; each
// key has its own state, so skipping them cannot hide or shift a balapool divergence.
static bool is_foreign(const char *key)
{
    static const char *const KEYS[] =
    {
        "hook", "wheel", "cerulean_bell", "crimson_heart", "aajk", "misprint", "business", "parking",
        "gros_michel", "cavendish", "8ball", "bloodstone", "space", "lucky_mult", "lucky_money", "glass",
    };
    for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++)
        if (strcmp(key, KEYS[i]) == 0) return true;
    return strncmp(key, "Tarot8ba", 8) == 0;    // the Tarot an 8 Ball makes (in-round creation; covered by the rolls replay)
}

// The oracle writes a NaN seed as the string "nan".
static bool same_seed(const Json *call, double val)
{
    const Json *s = get(call, "s");
    return s && (s->type == 's' ? strcmp(s->str, "nan") == 0 && isnan(val) : s->num == val);
}

static void check_rng(const Json *ev)
{
    char key[128];
    double val;
    Json *want = get(ev, "rng") ? get(ev, "rng")->child : NULL;
    fflush(g_trace);
    long end = ftell(g_trace);      // older, longer events may follow; each line ends in \n
    rewind(g_trace);
    for (int i = 0;; i++)
    {
        while (want && is_foreign(str(want, "k")))
        {
            if (!same_seed(want, pseudoseed(str(want, "k")))) fail("foreign roll %s differs", str(want, "k"));
            g_foreign++;
            want = want->next;
        }
        bool have = ftell(g_trace) < end - 1 && fscanf(g_trace, " %127[^\t]\t%lf", key, &val) == 2;
        if (!want && !have) break;
        if (!want || !have || strcmp(str(want, "k"), key) != 0 || !same_seed(want, val))
        {
            fail("rng call %d: golden %s %.17g, port %s %.17g", i, want ? str(want, "k") : "(none)",
                 want ? get(want, "s")->num : 0, have ? key : "(none)", have ? val : 0);
            break;
        }
        g_calls++;
        want = want->next;
    }
    rewind(g_trace);
}

static const char *const EDITIONS[] = { "", "foil", "holo", "polychrome", "negative" };
static const char *const SEALS[] = { "", "Gold", "Red", "Blue", "Purple" };

// The rest of the current file's line in hands.tsv: one hand per hand_list roll, in golden order.
static char g_hands_text[1 << 20];
static const char *g_hands;
typedef struct { char want[64][24]; int count, used; } HandQueue;   // the rolls of one event
static HandQueue g_orbital, g_to_do;
static int g_event_sort_id;             // cards above it were created by this event
static long g_hand_checks;

static void find_hands(const char *base)
{
    size_t len = strlen(base);
    g_hands = NULL;
    for (const char *p = g_hands_text; *p; p += strcspn(p, "\n"), p += *p == '\n')
        if (strncmp(p, base, len) == 0 && p[len] == '\t') g_hands = p + len + 1;
}

static void queue_hands(const Json *ev)
{
    g_orbital.count = g_orbital.used = g_to_do.count = g_to_do.used = 0;
    g_event_sort_id = strcmp(str(ev, "ev"), "run_start") == 0 ? 0 : g_st.next_sort_id;
    for (const Json *r = get(ev, "rng") ? get(ev, "rng")->child : NULL; r; r = r->next)
    {
        if (!get(r, "hand_list")) continue;
        HandQueue *q = strcmp(str(r, "k"), "orbital") == 0 ? &g_orbital : &g_to_do;
        size_t len = g_hands ? strcspn(g_hands, ",\r\n") : 0;
        if (len == 0 || len >= sizeof(q->want[0]) || q->count == 64) { fail("no hand in hands.tsv: run hands_dll.py"); return; }
        memcpy(q->want[q->count], g_hands, len);
        q->want[q->count++][len] = '\0';
        g_hands += len;
        g_hands += *g_hands == ',';
    }
}

static void check_hand_roll(const char *what, HandQueue *q, int hand)
{
    if (q->used >= q->count) { fail("%s: the game did not roll a hand here", what); return; }
    expect_str(what, q->want[q->used++], hand < 0 ? "(none)" : bala_hand_names[hand]);
    g_hand_checks++;
}

static void check_to_do(const BalaCard *card)
{
    if (card->center == BC_J_TODO_LIST && card->sort_id > g_event_sort_id) check_hand_roll("To Do List hand", &g_to_do, card->to_do_hand);
}

static void check_cards(const char *what, const Json *want, const BalaCard *cards, int n)
{
    int i = 0;
    if (!want) { fail("%s missing in the golden file", what); return; }
    for (const Json *w = want->child; w; w = w->next, i++)
    {
        if (i >= n) { fail("%s: golden has more than %d cards", what, n); return; }
        const BalaCard *c = &cards[i];
        char label[64];
        snprintf(label, sizeof(label), "%s %d", what, i + 1);
        expect_str(label, str(w, "key"), c->center == BC_NONE ? "(none)" : bala_centers[c->center].key);
        expect_str(label, str(w, "front"), c->front < 0 ? "" : bala_cards[c->front]);
        expect_str(label, str(w, "edition"), EDITIONS[c->edition]);
        expect_str(label, str(w, "seal"), SEALS[c->seal]);
        check_to_do(c);
        if ((get(w, "eternal") != NULL) != (c->eternal != 0)) fail("%s: eternal differs", label);
        g_cards++;
    }
    if (i != n) fail("%s: golden has %d cards, port %d", what, i, n);
}

static void check_centers(const char *what, const Json *want, const int16_t *centers, int n)
{
    BalaCard cards[BALA_MAX_VOUCHERS];
    memset(cards, 0, sizeof(cards));
    for (int i = 0; i < n; i++)
    {
        cards[i].center = centers[i];
        cards[i].front = -1;
    }
    check_cards(what, want, cards, n);
}

// The hand is displayed sorted, so compare it as a set with the top of the deck.
static void check_hand(const char *want, int size)
{
    int left[52] = { 0 };
    int n = 0;
    for (const char *p = want; *p; p += strcspn(p, " "), p += *p == ' ', n++)
        for (int f = 0; f < 52; f++)
            if (strncmp(p, bala_cards[f], 3) == 0) left[f]++;
    for (int i = 0; i < n && i < g_st.deck_count; i++)
        left[g_st.cards[g_st.deck[g_st.deck_count - 1 - i]].front]--;
    if (n == 0 || (size && n != size)) fail("hand: golden has %d cards", n);
    for (int f = 0; f < 52; f++)
        if (left[f]) { fail("hand: %s is on one side only", bala_cards[f]); return; }
}

static void check_shuffle(const Json *ev)
{
    // The golden order of the first shuffle predates the Checkered Deck's suit change.
    bool recolored = strcmp(str(ev, "ev"), "run_start") == 0 && bala_backs[g_st.back].center == BC_B_CHECKERED;
    for (Json *r = get(ev, "rng")->child; r; r = r->next)
    {
        if (strcmp(str(r, "op"), "shuffle") != 0 || is_foreign(str(r, "k"))) continue;
        const char *p = str(r, "order");
        int i = 0;
        for (; *p; p += 3, p += *p == ' ', i++)
        {
            char want[4] = { p[0], '_', p[2], 0 };
            if (recolored) want[0] = p[0] == 'C' ? 'S' : p[0] == 'D' ? 'H' : p[0];
            if (i >= g_st.deck_count || strcmp(want, bala_cards[g_st.cards[g_st.deck[i]].front]) != 0)
            {
                fail("%s: deck differs at %d", str(r, "k"), i);
                return;
            }
        }
        if (i != g_st.deck_count) fail("%s: golden deck has %d cards, port %d", str(r, "k"), i, g_st.deck_count);
    }
}

static const char *suit_name(char s)
{
    return s == 'S' ? "Spades" : s == 'H' ? "Hearts" : s == 'C' ? "Clubs" : "Diamonds";
}

static const char *rank_name(char r)
{
    static char digit[2];
    digit[0] = r;
    return r == 'T' ? "10" : r == 'J' ? "Jack" : r == 'Q' ? "Queen" : r == 'K' ? "King" : r == 'A' ? "Ace" : digit;
}

static void check_info(const Json *ev)
{
    const Json *info = get(ev, "info");
    char idol[32];
    if (!info) { fail("no info"); return; }
    if (num(info, "ante") != g_st.ante) fail("ante: golden %d, port %d", num(info, "ante"), g_st.ante);
    expect_str("boss", str(info, "boss"), bala_bosses[g_st.boss].key);
    expect_str("voucher", str(info, "voucher"), g_st.voucher == BC_NONE ? "" : bala_centers[g_st.voucher].key);
    expect_str("small tag", str(info, "tag_small"), bala_tags[g_st.tag_small].key);
    expect_str("big tag", str(info, "tag_big"), bala_tags[g_st.tag_big].key);
    snprintf(idol, sizeof(idol), "%s_%s", suit_name(bala_cards[g_st.idol_front][0]),
             rank_name(bala_cards[g_st.idol_front][2]));
    expect_str("idol", str(info, "idol"), idol);
    expect_str("mail", str(info, "mail"), rank_name(bala_cards[g_st.mail_front][2]));
    expect_str("ancient", str(info, "ancient"), suit_name(g_st.ancient_suit));
    expect_str("castle", str(info, "castle"), suit_name(bala_cards[g_st.castle_front][0]));
}

// --- Scenario -------------------------------------------------------------

typedef enum { ON_SMALL, ON_BIG, ON_BOSS } OnDeck;

static OnDeck g_on_deck;
static bool g_boss_beaten, g_skipping;
static int g_orbital_ante;          // orbital hands are rolled once per ante
static int g_joker_limit;
static int g_joker_count;
static int g_consumable_count, g_consumable_limit, g_halu_tarots;
static BalaCard g_pack[BALA_MAX_PACK];   // the open pack
static int g_pack_count;

// The blind select screen rolls a hand for each of Small, Big and Boss.
static void roll_orbital(void)
{
    if (g_orbital_ante == g_st.ante) return;
    g_orbital_ante = g_st.ante;
    for (int i = 0; i < 3; i++) check_hand_roll("orbital hand", &g_orbital, bala_roll_visible_hand(&g_st, "orbital"));
}

static void run_start(const Json *ev)
{
    int back = 0;
    while (back < BALA_BACK_COUNT && strcmp(bala_centers[bala_backs[back].center].key, str(ev, "deck")) != 0) back++;
    if (back == BALA_BACK_COUNT) { fail("unknown deck %s", str(ev, "deck")); return; }
    bala_init(&g_st, back, num(ev, "stake"));
    bala_start_run(&g_st, str(ev, "seed"));
    g_on_deck = ON_SMALL;
    g_boss_beaten = g_skipping = false;
    g_orbital_ante = 0;
    g_joker_count = g_pack_count = 0;
    g_joker_limit = 5 + (bala_backs[back].center == BC_B_BLACK) - (bala_backs[back].center == BC_B_PAINTED);
    roll_orbital();

    if (pseudohash(str(ev, "seed")) != get(ev, "hashed_seed")->num) fail("hashed_seed differs");
    const char *p = str(ev, "cards");
    int i = 0;
    for (; *p; p += 3, p += *p == ' ', i++)
        if (i >= g_st.card_count || strncmp(p, bala_cards[g_st.cards[i].front], 3) != 0) { fail("deck card %d", i); return; }
    if (i != g_st.card_count) fail("deck size: golden %d, port %d", i, g_st.card_count);

    int16_t held[2];
    int n = 0;
    for (int k = 0; k < 2; k++)
        if (bala_backs[back].consumables[k] != BC_NONE) held[n++] = bala_backs[back].consumables[k];
    check_centers("consumable", get(ev, "consumables"), held, n);
    g_consumable_count = n;
    g_consumable_limit = 2 + g_st.used_vouchers[BC_V_CRYSTAL_BALL] - (bala_backs[back].center == BC_B_NEBULA);
    check_centers("joker", get(ev, "jokers"), held, 0);
    if (get(ev, "editions")->child) fail("unexpected editions in the deck");

    const Json *rates = get(ev, "rates");
    const struct { const char *key; double val; } RATES[] =
    {
        { "joker", g_st.joker_rate }, { "tarot", g_st.tarot_rate }, { "planet", g_st.planet_rate },
        { "spectral", g_st.spectral_rate }, { "playing_card", g_st.playing_card_rate }, { "edition", g_st.edition_rate },
    };
    for (int k = 0; k < 6; k++)
        if (!get(rates, RATES[k].key) || get(rates, RATES[k].key)->num != RATES[k].val) fail("%s rate", RATES[k].key);
    check_info(ev);
}

static void take(const BalaCard *card)
{
    bala_card_taken(&g_st, card);
    if (bala_centers[card->center].set != BSET_JOKER) return;
    g_joker_count++;
    if (card->edition == BED_NEGATIVE) g_joker_limit++;
}

static void close_pack(void)
{
    for (int i = 0; i < g_pack_count; i++) bala_card_removed(&g_st, g_pack[i].center);
    g_pack_count = 0;
}

// Each Hallucination has a 1 in 2 chance of a Tarot when a pack opens, if there is room for it.
static void hallucinate(void)
{
    char key[32];
    int made = 0;
    snprintf(key, sizeof(key), "halu%d", g_st.ante);
    for (int i = g_st.owned[BC_J_HALLUCINATION]; i > 0 && g_consumable_count + made < g_consumable_limit; i--)
    {
        double seed = pseudoseed(key);
        fprintf(g_trace, "%s\t%.17g\n", key, seed);
        if (pseudorandom_s(seed) < 0.5) made++;
    }
    g_halu_tarots = made;
}

static void open_pack(const Json *ev, int pack)
{
    close_pack();
    hallucinate();
    g_pack_count = bala_open_pack(&g_st, pack, g_pack);
    check_cards("pack card", get(ev, "contents"), g_pack, g_pack_count);
    for (; g_halu_tarots > 0; g_halu_tarots--, g_consumable_count++)
    {
        BalaCard card = bala_create_card(&g_st, BTYPE_TAROT, false, false, BALA_NIL, false, BC_NONE, "hal");
        take(&card);
    }
}

static void create_commons(const char *append)
{
    for (int i = 0; i < 2 && g_joker_count < g_joker_limit; i++)
    {
        BalaCard card = bala_create_card(&g_st, BTYPE_JOKER, false, false, 0, false, BC_NONE, append);
        check_to_do(&card);
        take(&card);
    }
}

static bool spend_tag(int tag)
{
    for (int i = 0; i < g_st.tag_count; i++)
    {
        if (g_st.tags[i].triggered || g_st.tags[i].tag != tag) continue;
        g_st.tags[i].triggered = 1;
        return true;
    }
    return false;
}

static void skip_blind(void)
{
    int tag = g_on_deck == ON_SMALL ? g_st.tag_small : g_st.tag_big;
    bala_add_tag(&g_st, tag);
    while (spend_tag(BTAG_TOP_UP)) create_commons("top");
}

// Runs the next new_blind_choice tag. Returns the pack it opens, or BC_NONE when none is left.
static int next_choice_tag(void)
{
    for (int i = 0; i < g_st.tag_count; i++)
    {
        BalaTag *t = &g_st.tags[i];
        if (t->triggered) continue;
        int pack = t->tag == BTAG_CHARM ? BC_P_ARCANA_MEGA_1 : t->tag == BTAG_METEOR ? BC_P_CELESTIAL_MEGA_1 :
                   t->tag == BTAG_ETHEREAL ? BC_P_SPECTRAL_NORMAL_1 : t->tag == BTAG_STANDARD ? BC_P_STANDARD_MEGA_1 :
                   t->tag == BTAG_BUFFOON ? BC_P_BUFFOON_MEGA_1 : BC_NONE;
        if (pack == BC_NONE && t->tag != BTAG_BOSS) continue;
        t->triggered = 1;
        if (pack != BC_NONE) return pack;
        bala_reroll_boss(&g_st);
    }
    return BC_NONE;
}

static int find_center(const char *key)
{
    for (int i = 0; i < BC_COUNT; i++)
        if (strcmp(bala_centers[i].key, key) == 0) return i;
    return BC_NONE;
}

// The extra moves of states.lua.
static void replay_op(const Json *ev)
{
    const char *op = str(ev, "op"), *arg = str(ev, "arg");
    int slot = num(ev, "arg") - 1, center = find_center(arg);

    if (strcmp(op, "ban") == 0) g_st.banned[center] = 1;
    else if (strcmp(op, "lock") == 0) g_st.locked[center] = 1;
    else if (strcmp(op, "undiscover") == 0) g_st.undiscovered[center] = 1;
    else if (strcmp(op, "extinct") == 0) g_st.gros_michel_extinct = true;
    else if (strcmp(op, "rate") == 0) g_st.spectral_rate = 4;
    else if (strcmp(op, "release") == 0) bala_card_released(&g_st, center);
    else if (strcmp(op, "voucher") == 0 || strcmp(op, "redeem") == 0) bala_redeem_voucher(&g_st, center);
    else if (strcmp(op, "reroll_boss") == 0) bala_reroll_boss(&g_st);
    else if (strcmp(op, "close") == 0) close_pack();
    else if (strcmp(op, "joker") == 0)
    {
        BalaCard card = { .center = center, .front = -1 };
        bala_card_taken(&g_st, &card);
    }
    else if (strcmp(op, "play") == 0)
    {
        for (int i = 0; i < BHAND_COUNT; i++)
            if (strcmp(bala_hand_names[i], arg) == 0) g_st.hands_played[i]++, g_st.hand_visible[i] = 1;
    }
    else if (strcmp(op, "tag") == 0)
    {
        for (int i = 0; i < BTAG_COUNT; i++)
            if (strcmp(bala_tags[i].key, arg) == 0) bala_add_tag(&g_st, i);
    }
    else if (strcmp(op, "enhance") == 0)
    {
        for (int i = 1; i <= 5; i++) g_st.cards[i * 7 % g_st.card_count].center = center;
    }
    else if (strcmp(op, "buy") == 0) bala_take_shop_card(&g_st, slot);
    else if (strcmp(op, "pick") == 0)
    {
        bala_card_taken(&g_st, &g_pack[slot]);
        g_pack_count--;
        memmove(&g_pack[slot], &g_pack[slot + 1], (g_pack_count - slot) * sizeof(g_pack[0]));
    }
    else fail("unknown op '%s'", op);
    if (get(ev, "jokers")) check_cards("shop slot", get(ev, "jokers"), g_st.shop, g_st.shop_count);
}

static void replay_event(const Json *ev)
{
    const char *name = str(ev, "ev");
    char key[32];

    if (strcmp(name, "op") == 0) replay_op(ev);
    else if (strcmp(name, "run_start") == 0)
    {
        run_start(ev);
        check_shuffle(ev);
    }
    else if (strcmp(name, "tag_pack") == 0 || strcmp(name, "blind_skip") == 0)
    {
        if (!g_skipping) skip_blind();
        g_skipping = true;
        close_pack();
        int pack = next_choice_tag();
        if (strcmp(name, "tag_pack") == 0)
        {
            if (pack == BC_NONE) fail("golden opens a pack, port has no tag for it");
            else open_pack(ev, pack);
        }
        else
        {
            if (pack != BC_NONE) fail("port opens %s, golden does not", bala_centers[pack].key);
            check_info(ev);
            g_skipping = false;
            g_on_deck++;
        }
    }
    else if (strcmp(name, "round_start") == 0)
    {
        for (int i = g_st.owned[BC_J_RIFF_RAFF]; i > 0; i--) create_commons("rif");
        snprintf(key, sizeof(key), "nr%d", g_st.ante);
        bala_shuffle_deck(&g_st, key);
        check_shuffle(ev);
        check_hand(str(ev, "hand"), 0);
        expect_str("blind", str(ev, "blind"), g_on_deck == ON_SMALL ? "bl_small" : g_on_deck == ON_BIG ? "bl_big" :
                   bala_bosses[g_st.boss].key);
    }
    else if (strcmp(name, "round_end") == 0)
    {
        int hand = 0;
        while (hand < BHAND_COUNT && strcmp(bala_hand_names[hand], str(ev, "hand")) != 0) hand++;
        if (hand == BHAND_COUNT) { fail("unknown hand '%s'", str(ev, "hand")); return; }
        g_st.hands_played[hand]++;
        g_st.hand_visible[hand] = 1;
        g_boss_beaten = g_on_deck == ON_BOSS;
        bala_end_round(&g_st, g_boss_beaten);
        check_info(ev);
        // Back:trigger_effect: the Anaglyph Deck hands out a Double Tag after each boss.
        if (g_boss_beaten && bala_backs[g_st.back].center == BC_B_ANAGLYPH) bala_add_tag(&g_st, BTAG_DOUBLE);
        g_on_deck = g_boss_beaten ? ON_SMALL : g_on_deck + 1;
    }
    else if (strcmp(name, "shop") == 0)
    {
        snprintf(key, sizeof(key), "cashout%d", g_st.ante);
        bala_shuffle_deck(&g_st, key);
        check_shuffle(ev);
        if (g_boss_beaten)     // button_callbacks.lua:2949-2954: cash out rolls the next ante's tags and Boss
        {
            bala_next_blind_tags(&g_st);
            bala_next_boss(&g_st);
            g_boss_beaten = false;
        }
        bala_enter_shop(&g_st);
        check_cards("shop slot", get(ev, "jokers"), g_st.shop, g_st.shop_count);
        check_centers("voucher", get(ev, "vouchers"), g_st.shop_vouchers, g_st.shop_voucher_count);
        check_centers("booster", get(ev, "boosters"), g_st.packs, 2);
    }
    else if (strcmp(name, "reroll") == 0)
    {
        bala_reroll_shop(&g_st);
        check_cards("shop slot", get(ev, "jokers"), g_st.shop, g_st.shop_count);
    }
    else if (strcmp(name, "pack") == 0)
    {
        int pack = g_st.packs[num(ev, "slot") - 1];
        expect_str("pack", str(ev, "key"), bala_centers[pack].key);
        open_pack(ev, pack);
        // Only the first pack of a shop deals from the freshly shuffled deck.
        if (get(ev, "hand") && num(ev, "slot") == 1) check_hand(str(ev, "hand"), 0);
    }
    else if (strcmp(name, "blind_select") == 0)
    {
        close_pack();
        bala_leave_shop(&g_st);
        roll_orbital();
        check_info(ev);
    }
    else fail("unknown event '%s'", name);
}

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    char *text = malloc(size + 1);
    if (!text || fread(text, 1, size, f) != (size_t)size) die("cannot read a golden file");
    text[size] = '\0';
    fclose(f);
    return text;
}

static bool replay_file(const char *path)
{
    volatile int line = 0;
    volatile bool started = false, finished = false;
    g_error[0] = '\0';
    g_calls = g_cards = g_foreign = 0;
    char *const text = read_file(path);
    if (!text) { printf("FAIL %s: cannot open\n", path); return false; }
    find_hands(strrchr(path, '/') ? strrchr(path, '/') + 1 : path);
    volatile int last_ante = 8;

    for (char *volatile p = text; *p && !g_error[0];)
    {
        char *eol = p + strcspn(p, "\n");
        char *next = *eol ? eol + 1 : eol;
        *eol = '\0';
        line = line + 1;
        snprintf(g_where, sizeof(g_where), "line %d", line);
        g_text = p;
        g_node_count = 0;
        if (setjmp(g_bad_json))
        {
            fail("bad JSON (file cut short?)");
            break;
        }
        Json *ev = parse_value();
        snprintf(g_where, sizeof(g_where), "line %d %s ante %d", line, str(ev, "ev"), num(ev, "ante"));
        if (!started && strcmp(str(ev, "ev"), "run_start") != 0) fail("file does not begin with run_start");
        if (!started && get(ev, "last_ante")) last_ante = num(ev, "last_ante");
        started = true;
        rewind(g_trace);
        queue_hands(ev);
        if (!g_error[0]) replay_event(ev);
        if (g_orbital.used != g_orbital.count || g_to_do.used != g_to_do.count) fail("a hand roll was not checked");
        if (bala_overflowed(&g_st)) fail("overflow flag set");
        // An rng divergence is the root cause of a wrong result, so it is reported first.
        char result_error[sizeof(g_error)];
        strcpy(result_error, g_error);
        g_error[0] = '\0';
        check_rng(ev);
        if (!g_error[0]) strcpy(g_error, result_error);
        finished = strcmp(str(ev, "ev"), "round_end") == 0 && num(ev, "ante") == last_ante + 1;
        p = next;
    }
    free(text);
    if (!g_error[0] && !finished) fail("file stops before the boss of ante %d is beaten", last_ante);

    const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    if (g_error[0]) printf("FAIL %s: %s\n", base, g_error);
    else printf("PASS %s (%d events, %ld rng calls, %ld cards, %ld gameplay rolls skipped)\n", base, line, g_calls,
                g_cards, g_foreign);
    return !g_error[0];
}

int main(int argc, char **argv)
{
    int failed = 0;
    if (argc < 3) die("usage: replay TRACE_TMP FILE...");
    FILE *hands = fopen("tests/parity/pools/hands.tsv", "rb");
    if (!hands) die("run from the repo root: no tests/parity/pools/hands.tsv");
    if (fread(g_hands_text, 1, sizeof(g_hands_text), hands) == sizeof(g_hands_text)) die("hands.tsv is too big");
    fclose(hands);
    g_trace = fopen(argv[1], "w+b");
    if (!g_trace) die("cannot open the trace file");
    bala_set_trace(g_trace);
    for (int i = 2; i < argc; i++) failed += !replay_file(argv[i]);
    printf("%ld Orbital and To Do List hands compared with the game's DLL\n", g_hand_checks);
    printf("%d of %d golden files passed\n", argc - 2 - failed, argc - 2);
    fclose(g_trace);
    remove(argv[1]);
    return failed != 0;
}
