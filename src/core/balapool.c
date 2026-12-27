#include <string.h>
#include "core/balapool.h"
#include "core/ljrng.h"

// One free item in the largest pool needs more than this once in 10^33 draws.
#define BALA_MAX_RESAMPLES 5000

static FILE *g_trace;

void bala_set_trace(FILE *f) { g_trace = f; }

static double seed_for(const char *key)
{
    double v = pseudoseed(key);
    // Some seeds hash a key to NaN (Erratic on 7LB2WVPK is 52 Tens of Spades). randomseed reads
    // the raw bits, and only LuaJIT's NaN gives the game's cards; strtod returns other payloads.
    // Tested on the bits because the PSP build's -Ofast removes isnan().
    uint64_t bits;
    memcpy(&bits, &v, sizeof(bits));
    if ((bits & 0x7fffffffffffffffULL) > 0x7ff0000000000000ULL)
    {
        bits = 0x7ff8000000000000ULL;
        memcpy(&v, &bits, sizeof(v));
    }
    if (g_trace) fprintf(g_trace, "%s\t%.17g\n", key, v);
    return v;
}

bool bala_overflowed(const BalaState *st) { return st->overflow || pr_overflowed(); }

static double roll(const char *key) { return pseudorandom_s(seed_for(key)); }

static double roll_ante(const BalaState *st, const char *key)
{
    char buf[BALA_KEY_LEN + 12];
    snprintf(buf, sizeof(buf), "%s%d", key, st->ante);
    return roll(buf);
}

// pseudorandom_element on n candidates already in the game's sorted order.
static int pick(const char *key, int n)
{
    lj_randomseed(seed_for(key));
    return lj_random_n(n) - 1;
}

// --- Pools ----------------------------------------------------------------

static const char *const TYPE_NAMES[] =
{
    "Joker", "Tarot", "Planet", "Tarot_Planet", "Spectral", "Enhanced", "Base", "Voucher", "Tag"
};

static bool in_use(const BalaState *st, int center)
{
    return st->used[center] && !st->showman;
}

static bool deck_has(const BalaState *st, int center)
{
    for (int i = 0; i < st->card_count; i++)
        if (st->cards[i].center == center) return true;
    return false;
}

static bool voucher_available(const BalaState *st, int id)
{
    const BalaCenter *c = &bala_centers[id];
    if (st->used_vouchers[id]) return false;
    if (c->requires_key != BC_NONE && !st->used_vouchers[c->requires_key]) return false;
    for (int i = 0; i < st->shop_voucher_count; i++)
        if (st->shop_vouchers[i] == id) return false;
    return true;
}

static bool center_available(const BalaState *st, int id)
{
    const BalaCenter *c = &bala_centers[id];
    if (st->banned[id]) return false;
    if (c->set == BSET_ENHANCED) return true;
    if (c->extinct_flag != 0 && (c->extinct_flag > 0) != st->gros_michel_extinct) return false;
    if (in_use(st, id) || (st->locked[id] && c->rarity != 4)) return false;
    if (id == BC_C_SOUL || id == BC_C_BLACK_HOLE) return false;
    if (c->set == BSET_VOUCHER) return voucher_available(st, id);
    if (c->set == BSET_PLANET) return c->softlock_hand < 0 || st->hands_played[c->softlock_hand] > 0;
    if (c->gate != BC_NONE) return deck_has(st, c->gate);
    return true;
}

static bool tag_available(const BalaState *st, int id)
{
    const BalaTagProto *t = &bala_tags[id];
    if (st->banned_tags[id]) return false;
    if (t->requires_key != BC_NONE && st->undiscovered[t->requires_key]) return false;
    return t->min_ante == 0 || t->min_ante <= st->ante;
}

// Fills pool with ids (BTAG_* for tags, BC_* otherwise) or BALA_UNAVAILABLE; returns its length.
int bala_get_current_pool(BalaState *st, BalaType type, double rarity, bool legendary, const char *append,
                          int16_t *pool, char *pool_key)
{
    int n = 0, available = 0;

    if (type == BTYPE_TAG)
    {
        for (n = 0; n < BTAG_COUNT; n++)
        {
            bool ok = tag_available(st, n);
            pool[n] = ok ? n : BALA_UNAVAILABLE;
            available += ok;
        }
    }
    else
    {
        BalaPoolId id = BPOOL_ENHANCED;
        if (type == BTYPE_JOKER)
        {
            if (rarity < 0)
            {
                char key[BALA_KEY_LEN];
                snprintf(key, sizeof(key), "rarity%d%s", st->ante, append);
                rarity = roll(key);     // rolled even when legendary overrides it
            }
            id = legendary ? BPOOL_JOKER4 : rarity > 0.95 ? BPOOL_JOKER3 : rarity > 0.7 ? BPOOL_JOKER2 : BPOOL_JOKER1;
        }
        else if (type == BTYPE_TAROT) id = BPOOL_TAROT;
        else if (type == BTYPE_PLANET) id = BPOOL_PLANET;
        else if (type == BTYPE_TAROT_PLANET) id = BPOOL_TAROT_PLANET;
        else if (type == BTYPE_SPECTRAL) id = BPOOL_SPECTRAL;
        else if (type == BTYPE_VOUCHER) id = BPOOL_VOUCHER;

        for (n = 0; n < bala_pools[id].count; n++)
        {
            int c = bala_pools[id].items[n];
            bool ok = center_available(st, c);
            pool[n] = ok ? c : BALA_UNAVAILABLE;
            available += ok;
        }
        if (type == BTYPE_JOKER)
        {
            // common_events.lua:1971,2052: the legendary key has no append and no ante.
            if (legendary) snprintf(pool_key, BALA_KEY_LEN, "Joker4");
            else snprintf(pool_key, BALA_KEY_LEN, "Joker%d%s%d", (int)(id - BPOOL_JOKER1) + 1, append, st->ante);
        }
    }
    if (type != BTYPE_JOKER)
    {
        snprintf(pool_key, BALA_KEY_LEN, "%s%s%d", TYPE_NAMES[type], append, st->ante);
    }

    if (available == 0)
    {
        n = 1;
        switch (type)
        {
            case BTYPE_TAROT:
            case BTYPE_TAROT_PLANET: pool[0] = BC_C_STRENGTH; break;
            case BTYPE_PLANET:       pool[0] = BC_C_PLUTO; break;
            case BTYPE_SPECTRAL:     pool[0] = BC_C_INCANTATION; break;
            case BTYPE_VOUCHER:      pool[0] = BC_V_BLANK; break;
            case BTYPE_TAG:          pool[0] = BTAG_HANDY; break;
            default:                 pool[0] = BC_J_JOKER; break;
        }
    }
    return n;
}

// Draw from the pool, resampling with "_resample2", "_resample3", ... while UNAVAILABLE.
// The pool always has an available item, so the game's loop ends unless the RNG state is broken.
static int draw_from_pool(BalaState *st, const int16_t *pool, int n, const char *pool_key)
{
    char key[BALA_KEY_LEN + 24];
    int got = pool[pick(pool_key, n)];
    for (int it = 2; got == BALA_UNAVAILABLE; it++)
    {
        if (it > BALA_MAX_RESAMPLES)
        {
            // Not a draw: the run is flagged as broken, and callers need a valid id to index with.
            st->overflow = true;
            while (*pool == BALA_UNAVAILABLE) pool++;
            return *pool;
        }
        snprintf(key, sizeof(key), "%s_resample%d", pool_key, it);
        got = pool[pick(key, n)];
    }
    return got;
}

int bala_get_next_voucher_key(BalaState *st, bool from_tag)
{
    int16_t pool[BALA_POOL_MAX];
    char key[BALA_KEY_LEN];
    int n = bala_get_current_pool(st, BTYPE_VOUCHER, BALA_NIL, false, "", pool, key);
    return draw_from_pool(st, pool, n, from_tag ? "Voucher_fromtag" : key);
}

int bala_get_next_tag_key(BalaState *st, const char *append)
{
    int16_t pool[BALA_POOL_MAX];
    char key[BALA_KEY_LEN];
    int n = bala_get_current_pool(st, BTYPE_TAG, BALA_NIL, false, append, pool, key);
    return draw_from_pool(st, pool, n, key);
}

// The bare math.random calls of Card:init (card.lua:47, the discard position) and of Card:start_materialize
// (card.lua:4335, the way it wobbles). Only get_pack ever reads the state they leave.
static void card_built(bool materialize)
{
    for (int i = 0; i < (materialize ? 4 : 3); i++) (void)lj_random();
}

int bala_get_pack(BalaState *st, const char *key, int kind)
{
    // common_events.lua:1945: the first pack of the run is a Buffoon Pack and rolls no key. Which of the two
    // pictures it has comes from the bare math.random, so from what the last seeded draw and the cards built since
    // left behind. The whole shop is built in one event (game.lua:3089), so no animation gets in between.
    if (!st->first_shop_buffoon && !st->banned[BC_P_BUFFOON_NORMAL_1])
    {
        st->first_shop_buffoon = true;
        if (st->voucher != BC_NONE) card_built(true);   // the shop's voucher is built just before
        return lj_random_range(1, 2) == 1 ? BC_P_BUFFOON_NORMAL_1 : BC_P_BUFFOON_NORMAL_2;
    }
    const BalaPool *pool = &bala_pools[BPOOL_BOOSTER];
    double cume = 0, it = 0;
    for (int i = 0; i < pool->count; i++)
    {
        const BalaCenter *c = &bala_centers[pool->items[i]];
        if ((kind < 0 || kind == c->kind) && !st->banned[pool->items[i]]) cume += c->weight;
    }
    double poll = roll_ante(st, key) * cume;
    for (int i = 0; i < pool->count; i++)
    {
        const BalaCenter *c = &bala_centers[pool->items[i]];
        if (st->banned[pool->items[i]]) continue;
        if (kind < 0 || kind == c->kind) it += c->weight;
        if (it >= poll && it - c->weight <= poll) return pool->items[i];
    }
    return BC_NONE;
}

int bala_get_new_boss(BalaState *st)
{
    int eligible[BBL_COUNT], n = 0, min_use = 100;
    int ante = st->ante > 1 ? st->ante : 1;
    bool showdown = st->ante >= 2 && st->ante % st->win_ante == 0;

    for (int i = 0; i < BBL_COUNT; i++)
    {
        const BalaBossProto *b = &bala_bosses[i];
        if (b->showdown ? !showdown : (showdown || b->min_ante > ante)) continue;
        if (st->banned_bosses[i]) continue;
        if (st->bosses_used[i] < min_use) min_use = st->bosses_used[i];
        eligible[n++] = i;
    }
    int left = 0;
    for (int i = 0; i < n; i++)
        if (st->bosses_used[eligible[i]] <= min_use) eligible[left++] = eligible[i];

    int boss = eligible[pick("boss", left)];
    st->bosses_used[boss]++;
    return boss;
}

// --- Cards ----------------------------------------------------------------

BalaEdition bala_poll_edition(const BalaState *st, const char *key, double mod, bool no_neg, bool guaranteed)
{
    double p = roll(key);
    if (guaranteed)
    {
        if (p > 1 - 0.003 * 25 && !no_neg) return BED_NEGATIVE;
        if (p > 1 - 0.006 * 25) return BED_POLYCHROME;
        if (p > 1 - 0.02 * 25) return BED_HOLO;
        if (p > 1 - 0.04 * 25) return BED_FOIL;
        return BED_NONE;
    }
    if (p > 1 - 0.003 * mod && !no_neg) return BED_NEGATIVE;
    if (p > 1 - 0.006 * st->edition_rate * mod) return BED_POLYCHROME;
    if (p > 1 - 0.02 * st->edition_rate * mod) return BED_HOLO;
    if (p > 1 - 0.04 * st->edition_rate * mod) return BED_FOIL;
    return BED_NONE;
}

int bala_roll_visible_hand(const BalaState *st, const char *key)
{
    int hands[BHAND_COUNT], n = 0;
    for (int i = 0; i < BHAND_COUNT; i++)
        if (st->hand_visible[bala_hand_pairs[i]]) hands[n++] = bala_hand_pairs[i];
    return hands[pick(key, n)];
}

// Card(): every new card is marked used and takes a sort_id; To Do List rolls its hand.
static BalaCard new_card(BalaState *st, int center, int front)
{
    BalaCard card = { .center = center, .front = front, .to_do_hand = -1, .sort_id = ++st->next_sort_id };
    st->used[center] = 1;
    if (center == BC_J_TODO_LIST) card.to_do_hand = bala_roll_visible_hand(st, "to_do");
    int set = bala_centers[center].set;
    card_built(set == BSET_TAROT || set == BSET_PLANET || set == BSET_SPECTRAL);
    return card;
}

// game.lua P_CENTERS perishable_compat == false: the jokers that keep what they gained.
static bool perishable_compat(int center)
{
    switch (center)
    {
        case BC_J_CEREMONIAL: case BC_J_RIDE_THE_BUS: case BC_J_RUNNER: case BC_J_CONSTELLATION:
        case BC_J_GREEN_JOKER: case BC_J_RED_CARD: case BC_J_MADNESS: case BC_J_SQUARE: case BC_J_VAMPIRE:
        case BC_J_HOLOGRAM: case BC_J_ROCKET: case BC_J_OBELISK: case BC_J_LUCKY_CAT: case BC_J_FLASH:
        case BC_J_TROUSERS: case BC_J_CASTLE: case BC_J_GLASS: case BC_J_WEE:
            return false;
        default:
            return true;
    }
}

BalaCard bala_create_card(BalaState *st, BalaType type, int area, bool legendary, double rarity,
                          bool soulable, int forced, const char *append)
{
    char key[BALA_KEY_LEN];
    int center, front = -1;

    if (forced == BC_NONE && soulable && !st->banned[BC_C_SOUL])
    {
        snprintf(key, sizeof(key), "soul_%s", TYPE_NAMES[type]);
        if ((type == BTYPE_TAROT || type == BTYPE_SPECTRAL || type == BTYPE_TAROT_PLANET) &&
            !in_use(st, BC_C_SOUL) && roll_ante(st, key) > 0.997)
        {
            forced = BC_C_SOUL;
        }
        // Spectral rolls both, and Black Hole wins over The Soul.
        if ((type == BTYPE_PLANET || type == BTYPE_SPECTRAL) &&
            !in_use(st, BC_C_BLACK_HOLE) && roll_ante(st, key) > 0.997)
        {
            forced = BC_C_BLACK_HOLE;
        }
    }
    if (type == BTYPE_BASE) forced = BC_C_BASE;

    if (forced != BC_NONE && !st->banned[forced])
    {
        center = forced;
        switch (bala_centers[forced].set)
        {
            case BSET_JOKER:    type = BTYPE_JOKER; break;
            case BSET_TAROT:    type = BTYPE_TAROT; break;
            case BSET_PLANET:   type = BTYPE_PLANET; break;
            case BSET_SPECTRAL: type = BTYPE_SPECTRAL; break;
            case BSET_ENHANCED: type = BTYPE_ENHANCED; break;
            default: break;
        }
    }
    else
    {
        int16_t pool[BALA_POOL_MAX];
        int n = bala_get_current_pool(st, type, rarity, legendary, append, pool, key);
        center = draw_from_pool(st, pool, n, key);
    }

    if (type == BTYPE_BASE || type == BTYPE_ENHANCED)
    {
        snprintf(key, sizeof(key), "front%s%d", append, st->ante);
        front = pick(key, 52);
    }

    BalaCard card = new_card(st, center, front);
    if (type == BTYPE_JOKER)
    {
        if (st->all_eternal) card.eternal = bala_centers[center].eternal_compat;
        if (area != BAREA_NONE)     // common_events.lua:2137: the first poll is rolled on every stake
        {
            double poll = roll_ante(st, area == BAREA_PACK ? "packetper" : "etperpoll");
            if (st->eternals_in_shop && poll > 0.7) card.eternal = bala_centers[center].eternal_compat;
            else if (st->perishables_in_shop && poll > 0.4 && poll <= 0.7) card.perishable = !card.eternal && perishable_compat(center);
            if (st->rentals_in_shop && roll_ante(st, area == BAREA_PACK ? "packssjr" : "ssjr") > 0.7) card.rental = 1;
        }
        snprintf(key, sizeof(key), "edi%s%d", append, st->ante);
        card.edition = bala_poll_edition(st, key, 1, false, false);
    }
    return card;
}

void bala_card_taken(BalaState *st, const BalaCard *card)
{
    if (card->front >= 0)
    {
        if (st->card_count >= BALA_MAX_CARDS)
        {
            st->overflow = true;
            return;
        }
        // CardArea:emplace puts a card at the bottom of the deck, which is dealt from the end.
        memmove(&st->deck[1], &st->deck[0], st->deck_count++ * sizeof(st->deck[0]));
        st->deck[0] = st->card_count;
        st->cards[st->card_count++] = *card;
        return;
    }
    st->owned[card->center]++;
    st->used[card->center] = 1;
    if (card->center == BC_J_RING_MASTER) st->showman = true;
}

void bala_card_removed(BalaState *st, int center)
{
    if (st->owned[center] == 0) st->used[center] = 0;
}

void bala_card_released(BalaState *st, int center)
{
    if (st->owned[center] > 0) st->owned[center]--;
    if (center == BC_J_RING_MASTER) st->showman = st->owned[center] > 0;
    bala_card_removed(st, center);
}

// --- Shop -----------------------------------------------------------------

static void push_tag(BalaState *st, int tag)
{
    if (st->tag_count == BALA_MAX_TAGS)     // drop spent tags
    {
        st->tag_count = 0;
        for (int i = 0; i < BALA_MAX_TAGS; i++)
            if (!st->tags[i].triggered) st->tags[st->tag_count++] = st->tags[i];
        if (st->tag_count == BALA_MAX_TAGS)
        {
            st->overflow = true;
            return;
        }
    }
    st->tags[st->tag_count++] = (BalaTag){ .tag = tag };
}

void bala_add_tag(BalaState *st, int tag)
{
    int copies = 1;
    for (int i = 0; i < st->tag_count && tag != BTAG_DOUBLE; i++)
    {
        BalaTag *t = &st->tags[i];
        if (t->triggered || t->tag != BTAG_DOUBLE) continue;
        t->triggered = 1;
        copies++;
    }
    while (copies-- > 0) push_tag(st, tag);
}

// store_joker_modify: the first edition tag turns an editionless joker into its edition.
static void apply_edition_tag(BalaState *st, BalaCard *card)
{
    if (card->edition != BED_NONE || bala_centers[card->center].set != BSET_JOKER) return;
    for (int i = 0; i < st->tag_count; i++)
    {
        BalaTag *t = &st->tags[i];
        if (t->triggered) continue;
        if (t->tag == BTAG_FOIL) card->edition = BED_FOIL;
        else if (t->tag == BTAG_HOLO) card->edition = BED_HOLO;
        else if (t->tag == BTAG_POLYCHROME) card->edition = BED_POLYCHROME;
        else if (t->tag == BTAG_NEGATIVE) card->edition = BED_NEGATIVE;
        else continue;
        t->triggered = 1;
        return;
    }
}

// store_joker_create: Uncommon and Rare tags take over a shop slot.
static bool create_from_tag(BalaState *st, BalaCard *card)
{
    for (int i = 0; i < st->tag_count; i++)
    {
        BalaTag *t = &st->tags[i];
        if (t->triggered || (t->tag != BTAG_RARE && t->tag != BTAG_UNCOMMON)) continue;
        t->triggered = 1;
        if (t->tag == BTAG_RARE)
        {
            int rares = 0;
            for (int j = 0; j < bala_pools[BPOOL_JOKER3].count; j++)
                rares += st->owned[bala_pools[BPOOL_JOKER3].items[j]] > 0;
            if (rares >= bala_pools[BPOOL_JOKER3].count)
            {
                t->triggered = BTAG_NOPE;
                continue;
            }
            *card = bala_create_card(st, BTYPE_JOKER, BAREA_SHOP, false, 1, false, BC_NONE, "rta");
        }
        else
        {
            *card = bala_create_card(st, BTYPE_JOKER, BAREA_SHOP, false, 0.9, false, BC_NONE, "uta");
        }
        return true;
    }
    return false;
}

BalaCard bala_create_card_for_shop(BalaState *st)
{
    BalaCard card = { .center = BC_NONE, .front = -1, .to_do_hand = -1 };
    if (create_from_tag(st, &card))
    {
        apply_edition_tag(st, &card);
        return card;
    }

    bool illusion = st->used_vouchers[BC_V_ILLUSION];
    double total = st->joker_rate + st->tarot_rate + st->planet_rate + st->playing_card_rate + st->spectral_rate;
    double polled = roll_ante(st, "cdt") * total;
    // Rolled for every slot once Illusion is owned, whatever the slot turns out to be.
    BalaType playing = illusion && roll("illusion") > 0.6 ? BTYPE_ENHANCED : BTYPE_BASE;
    const struct { BalaType type; double rate; } slots[] =
    {
        { BTYPE_JOKER, st->joker_rate },
        { BTYPE_TAROT, st->tarot_rate },
        { BTYPE_PLANET, st->planet_rate },
        { playing, st->playing_card_rate },
        { BTYPE_SPECTRAL, st->spectral_rate },
    };

    double check = 0;
    for (int i = 0; i < 5; i++)
    {
        if (polled > check && polled <= check + slots[i].rate)
        {
            card = bala_create_card(st, slots[i].type, BAREA_SHOP, false, BALA_NIL, false, BC_NONE, "sho");
            apply_edition_tag(st, &card);
            if (card.front >= 0 && illusion && roll("illusion") > 0.8)
            {
                double p = roll("illusion");
                card.edition = p > 1 - 0.15 ? BED_POLYCHROME : p > 0.5 ? BED_HOLO : BED_FOIL;
            }
            return card;
        }
        check += slots[i].rate;
    }
    return card;
}

static void fill_shop(BalaState *st)
{
    if (st->shop_joker_max > BALA_MAX_SHOP) st->overflow = true;
    while (st->shop_count < st->shop_joker_max && st->shop_count < BALA_MAX_SHOP)
    {
        BalaCard card = bala_create_card_for_shop(st);
        st->shop[st->shop_count++] = card;
    }
}

static void clear_shop_cards(BalaState *st)
{
    for (int i = 0; i < st->shop_count; i++)
        if (st->shop[i].center != BC_NONE) bala_card_removed(st, st->shop[i].center);
    st->shop_count = 0;
}

void bala_enter_shop(BalaState *st)
{
    st->in_shop = true;
    fill_shop(st);
    st->shop_voucher_count = 0;
    if (st->voucher != BC_NONE) st->shop_vouchers[st->shop_voucher_count++] = st->voucher;
    for (int i = 0; i < 2; i++)
        if (st->packs[i] == BC_NONE) st->packs[i] = bala_get_pack(st, "shop_pack", -1);
    for (int i = 0; i < st->tag_count; i++)
    {
        if (st->tags[i].tag != BTAG_VOUCHER || st->tags[i].triggered) continue;
        st->tags[i].triggered = 1;
        bala_add_voucher_tag(st);
    }
}

void bala_reroll_shop(BalaState *st)
{
    clear_shop_cards(st);
    fill_shop(st);
}

void bala_leave_shop(BalaState *st)
{
    clear_shop_cards(st);
    st->shop_voucher_count = 0;
    st->in_shop = false;
}

BalaCard bala_take_shop_card(BalaState *st, int slot)
{
    BalaCard card = st->shop[slot];
    st->shop_count--;
    memmove(&st->shop[slot], &st->shop[slot + 1], (st->shop_count - slot) * sizeof(card));
    bala_card_taken(st, &card);
    return card;
}

int bala_add_voucher_tag(BalaState *st)
{
    int v = bala_get_next_voucher_key(st, true);
    if (st->shop_voucher_count < BALA_MAX_VOUCHERS) st->shop_vouchers[st->shop_voucher_count++] = v;
    else st->overflow = true;
    return v;
}

// Card.apply_to_run, limited to what the draws read.
static void apply_voucher(BalaState *st, int center)
{
    double extra = bala_centers[center].extra;
    st->used_vouchers[center] = 1;
    switch (center)
    {
        case BC_V_OVERSTOCK_NORM:
        case BC_V_OVERSTOCK_PLUS:
            st->shop_joker_max++;
            if (st->in_shop) fill_shop(st);
            break;
        case BC_V_TAROT_MERCHANT:
        case BC_V_TAROT_TYCOON:   st->tarot_rate = 4 * extra; break;
        case BC_V_PLANET_MERCHANT:
        case BC_V_PLANET_TYCOON:  st->planet_rate = 4 * extra; break;
        case BC_V_HONE:
        case BC_V_GLOW_UP:        st->edition_rate = extra; break;
        case BC_V_MAGIC_TRICK:
        case BC_V_ILLUSION:       st->playing_card_rate = extra; break;
        case BC_V_HIEROGLYPH:
        case BC_V_PETROGLYPH:     st->ante -= (int)extra; break;
        default: break;
    }
}

void bala_redeem_voucher(BalaState *st, int center)
{
    // Card:redeem forgets current_round.voucher only for the regular shop voucher.
    if (center == st->voucher) st->voucher = BC_NONE;
    for (int i = 0; i < st->shop_voucher_count; i++)
    {
        if (st->shop_vouchers[i] != center) continue;
        st->shop_voucher_count--;
        memmove(&st->shop_vouchers[i], &st->shop_vouchers[i + 1],
                (st->shop_voucher_count - i) * sizeof(st->shop_vouchers[0]));
        break;
    }
    apply_voucher(st, center);
}

// --- Packs ----------------------------------------------------------------

// Telescope: the planet of the most played hand; the first in handlist order wins ties.
static int telescope_planet(const BalaState *st)
{
    int hand = -1, tally = 0;
    for (int i = 0; i < BHAND_COUNT; i++)
    {
        if (st->hand_visible[i] && st->hands_played[i] > tally)
        {
            hand = i;
            tally = st->hands_played[i];
        }
    }
    for (int i = 0; hand >= 0 && i < bala_pools[BPOOL_PLANET].count; i++)
        if (bala_centers[bala_pools[BPOOL_PLANET].items[i]].hand == hand) return bala_pools[BPOOL_PLANET].items[i];
    return BC_NONE;
}

static BalaCard standard_pack_card(BalaState *st)
{
    char key[BALA_KEY_LEN];
    BalaType type = roll_ante(st, "stdset") > 0.6 ? BTYPE_ENHANCED : BTYPE_BASE;
    BalaCard card = bala_create_card(st, type, false, false, BALA_NIL, true, BC_NONE, "sta");
    snprintf(key, sizeof(key), "standard_edition%d", st->ante);
    card.edition = bala_poll_edition(st, key, 2, true, false);
    if (roll_ante(st, "stdseal") > 1 - 0.02 * 10)
    {
        double p = roll_ante(st, "stdsealtype");
        card.seal = p > 0.75 ? BSEAL_RED : p > 0.5 ? BSEAL_BLUE : p > 0.25 ? BSEAL_GOLD : BSEAL_PURPLE;
    }
    return card;
}

int bala_open_pack(BalaState *st, int pack, BalaCard *out)
{
    int size = (int)bala_centers[pack].extra;
    for (int i = 0; i < size; i++)
    {
        BalaType type = BTYPE_JOKER;
        const char *append = "buf";
        int forced = BC_NONE;
        switch (bala_centers[pack].kind)
        {
            case BPACK_ARCANA:
                type = BTYPE_TAROT;
                append = "ar1";
                if (st->used_vouchers[BC_V_OMEN_GLOBE] && roll("omen_globe") > 0.8)
                {
                    type = BTYPE_SPECTRAL;
                    append = "ar2";
                }
                break;
            case BPACK_CELESTIAL:
                type = BTYPE_PLANET;
                append = "pl1";
                if (i == 0 && st->used_vouchers[BC_V_TELESCOPE]) forced = telescope_planet(st);
                break;
            case BPACK_SPECTRAL:
                type = BTYPE_SPECTRAL;
                append = "spe";
                break;
            case BPACK_STANDARD:
                out[i] = standard_pack_card(st);
                continue;
            default: break;
        }
        out[i] = bala_create_card(st, type, BAREA_PACK, false, BALA_NIL, true, forced, append);
    }
    return size;
}

// --- Run flow -------------------------------------------------------------

// Indices of st->cards ordered by sort_id. They are nearly sorted already.
static int sorted_cards(const BalaState *st, bool skip_stone, int *out)
{
    int n = 0;
    for (int i = 0; i < st->card_count; i++)
    {
        if (skip_stone && st->cards[i].center == BC_M_STONE) continue;
        int j = n++;
        for (; j > 0 && st->cards[out[j - 1]].sort_id > st->cards[i].sort_id; j--) out[j] = out[j - 1];
        out[j] = i;
    }
    return n;
}

// Every shuffle happens with the whole of G.playing_cards back in the deck.
void bala_shuffle_deck(BalaState *st, const char *key)
{
    int order[BALA_MAX_CARDS];
    st->deck_count = sorted_cards(st, false, order);
    pseudoshuffle_int(order, st->deck_count, seed_for(key));
    for (int i = 0; i < st->deck_count; i++) st->deck[i] = order[i];
}

static int pick_card_front(const BalaState *st, const int *cards, int n, const char *name)
{
    char key[BALA_KEY_LEN];
    if (n == 0) return -1;
    snprintf(key, sizeof(key), "%s%d", name, st->ante);
    return st->cards[cards[pick(key, n)]].front;
}

// reset_idol_card, reset_mail_rank, reset_ancient_card, reset_castle_card.
static void reset_round_cards(BalaState *st)
{
    int cards[BALA_MAX_CARDS];
    char key[BALA_KEY_LEN];
    int n = sorted_cards(st, true, cards);
    st->idol_front = pick_card_front(st, cards, n, "idol");
    st->mail_front = pick_card_front(st, cards, n, "mail");
    char suits[4];
    int left = 0;
    for (const char *s = "SHCD"; *s; s++)
        if (*s != st->ancient_suit) suits[left++] = *s;     // common_events.lua:2304: never the same suit twice
    snprintf(key, sizeof(key), "anc%d", st->ante);
    st->ancient_suit = suits[pick(key, left)];
    st->castle_front = pick_card_front(st, cards, n, "cas");
}

void bala_init(BalaState *st, int back, int stake)
{
    const BalaBack *b = &bala_backs[back];
    memset(st, 0, sizeof(*st));
    st->ante = 1;
    st->win_ante = BALA_WIN_ANTE;
    st->stake = stake;
    st->back = back;
    st->joker_rate = BALA_JOKER_RATE;
    st->tarot_rate = BALA_TAROT_RATE;
    st->planet_rate = BALA_PLANET_RATE;
    st->spectral_rate = b->spectral_rate > 0 ? b->spectral_rate : BALA_SPECTRAL_RATE;
    st->playing_card_rate = BALA_PLAYING_CARD_RATE;
    st->edition_rate = BALA_EDITION_RATE;
    st->eternals_in_shop = stake >= 4;
    st->perishables_in_shop = stake >= 7;
    st->rentals_in_shop = stake >= 8;
    st->shop_joker_max = BALA_SHOP_JOKER_MAX;
    st->voucher = st->packs[0] = st->packs[1] = BC_NONE;
    memcpy(st->hand_visible, bala_hand_visible, sizeof(st->hand_visible));
    for (int i = 0; i < 3; i++)
        if (b->vouchers[i] != BC_NONE) apply_voucher(st, b->vouchers[i]);
}

static void build_deck(BalaState *st)
{
    const BalaBack *b = &bala_backs[st->back];
    int counts[52] = { 0 };
    for (int i = 0; i < 52; i++) counts[b->erratic ? pick("erratic", 52) : i]++;

    // The game sorts the list by suit..rank, which is the order of bala_cards.
    for (int front = 0; front < 52; front++)
    {
        if (b->remove_faces && strchr("JQK", bala_cards[front][2])) continue;
        while (counts[front]-- > 0) st->cards[st->card_count++] = new_card(st, BC_C_BASE, front);
    }
}

void bala_start_run(BalaState *st, const char *seed)
{
    const BalaBack *b = &bala_backs[st->back];
    pr_set_seed(seed);
    st->boss = bala_get_new_boss(st);
    if (!st->tutorial_start)
    {
        st->voucher = bala_get_next_voucher_key(st, false);
        bala_next_blind_tags(st);
    }
    build_deck(st);
    bala_shuffle_deck(st, "shuffle");
    reset_round_cards(st);

    // Queued as events by Back:apply_to_run, so they run after the draws above.
    for (int i = 0; i < 2; i++)
    {
        if (b->consumables[i] == BC_NONE) continue;
        BalaCard card = bala_create_card(st, BTYPE_TAROT, BAREA_NONE, false, BALA_NIL, false, b->consumables[i], "deck");
        bala_card_taken(st, &card);
    }
    if (b->center == BC_B_CHECKERED)
    {
        // bala_cards runs C, D, H, S: Clubs become Spades and Diamonds become Hearts.
        for (int i = 0; i < st->card_count; i++)
        {
            int suit = st->cards[i].front / 13;
            if (suit < 2) st->cards[i].front += (3 - 2 * suit) * 13;
        }
    }
}

void bala_end_round(BalaState *st, bool boss_defeated)
{
    if (boss_defeated)
    {
        st->ante++;
        st->voucher = bala_get_next_voucher_key(st, false);
    }
    st->packs[0] = st->packs[1] = BC_NONE;
    reset_round_cards(st);
}

void bala_next_blind_tags(BalaState *st)
{
    st->tag_small = bala_get_next_tag_key(st, "");
    st->tag_big = bala_get_next_tag_key(st, "");
}

void bala_next_boss(BalaState *st)
{
    st->boss = bala_get_new_boss(st);
    st->boss_rerolled = false;
}

void bala_reroll_boss(BalaState *st)
{
    st->boss_rerolled = true;
    st->boss = bala_get_new_boss(st);
}
