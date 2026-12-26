// core/jokers.c has its own small create_card() (the host suite does not link balapool). This checks it against
// core/balapool.c, which is proven against the real Lua: same draws, same results, for thousands of random states.

#include "global.h"
#include "core/jokers.h"
#include "core/ljrng.h"
#include "core/balapool.h"

static const int g_planet_of[PLANET_TYPE_COUNT] = { PLANET_TYPE_MERCURY, PLANET_TYPE_VENUS, PLANET_TYPE_EARTH, PLANET_TYPE_MARS,
    PLANET_TYPE_JUPITER, PLANET_TYPE_SATURN, PLANET_TYPE_URANUS, PLANET_TYPE_NEPTUNE, PLANET_TYPE_PLUTO, PLANET_TYPE_PLANET_X,
    PLANET_TYPE_CERES, PLANET_TYPE_ERIS };

static int g_checks, g_failures;

static void check(bool ok, const char *what, int round, int got, int want)
{
    g_checks++;
    if (ok || g_failures++ > 10) return;
    printf("     pools round %d %s: port %d, game %d\n", round, what, got, want);
}

// One number for the whole key table: which keys exist and how far each one is
static double key_sum(void)
{
    double sum = 0, val;
    const char *k;
    // weighted by key, not by position: To Do List and the edition roll use different keys, so their order is free
    for (int i = 0; i < pr_key_count(); i++) if (pr_key_at(i, &k, &val)) sum += floor(val * pseudohash(k) * 1e12);
    return sum;
}

int main(void)
{
    static BalaState bala;
    static struct GameState gs;
    unsigned lcg = 1;
#define RND(n) ((int)(((lcg = lcg * 1664525u + 1013904223u) >> 8) % (unsigned)(n)))

    for (int round = 0; round < 4000; round++)
    {
        char seed[16];
        snprintf(seed, sizeof(seed), "POOL%04d", round);
        bala_init(&bala, 0, 1);
        bala_start_run(&bala, seed);
        memset(&gs, 0, sizeof(gs));
        gs.stage = GAME_STAGE_INGAME;
        gs.ante = bala.ante = 1 + RND(8);

        // own a few jokers and consumables; every 10th round nearly all of one pool, to force long resample chains
        int jokers = round % 10 == 0 ? 130 : RND(8);
        for (int i = 0; i < jokers; i++)
        {
            int type = RND(JOKER_TYPE_COUNT);
            if (type == JOKER_TYPE_SHOWMAN) continue;
            gs.jokers.jokers[gs.jokers.joker_count++].type = (uint8_t)type;
            bala.used[BC_J_JOKER + type] = 1;
        }
        int consumables = round % 10 == 1 ? 60 : RND(4);
        for (int i = 0; i < consumables; i++)
        {
            struct ConsumableItem *item = &gs.consumables.items[gs.consumables.item_count++];
            int kind = RND(3), n = RND(kind == 0 ? TAROT_TYPE_COUNT : kind == 1 ? PLANET_TYPE_COUNT : SPECTRAL_TYPE_POOL_COUNT);
            item->type = kind == 0 ? ITEM_TYPE_TAROT : kind == 1 ? ITEM_TYPE_PLANET : ITEM_TYPE_SPECTRAL;
            if (kind == 0) item->tarot.type = n;
            else if (kind == 1) item->planet.type = g_planet_of[n];
            else item->spectral.type = n;
            bala.used[(kind == 0 ? BC_C_FOOL : kind == 1 ? BC_C_MERCURY : BC_C_FAMILIAR) + n] = 1;
        }

        int kind = RND(4);
        static const char *const app[4] = { "8ba", "pri", "sixth", "jud" };
        static const BalaType types[4] = { BTYPE_TAROT, BTYPE_PLANET, BTYPE_SPECTRAL, BTYPE_JOKER };
        int rarity = kind == 3 ? RND(3) : -1;           // rolled / common / rare
        pr_set_seed(seed);
        BalaCard want = bala_create_card(&bala, types[kind], false, false, rarity == 1 ? 0.0 : rarity == 2 ? 0.99 : -1.0,
                                         false, BC_NONE, app[kind]);
        double want_keys = key_sum();
        pr_set_seed(seed);
        int got;
        if (kind == 3)
        {
            struct Joker j = joker_draw_new(&gs, rarity == 1 ? JOKER_RARITY_COMMON : rarity == 2 ? JOKER_RARITY_RARE : -1, app[kind]);
            got = BC_J_JOKER + j.type;
            static const int editions[] = { BED_NONE, BED_FOIL, BED_HOLO, BED_POLYCHROME, BED_NEGATIVE };
            check(editions[j.edition] == want.edition, "edition", round, editions[j.edition], want.edition);
        }
        else
        {
            got = joker_draw_consumable(&gs, kind == 0 ? ITEM_TYPE_TAROT : kind == 1 ? ITEM_TYPE_PLANET : ITEM_TYPE_SPECTRAL, app[kind], -1);
            if (kind == 1) for (int i = 0; i < PLANET_TYPE_COUNT; i++) if (g_planet_of[i] == got) { got = i; break; }
            got += kind == 0 ? BC_C_FOOL : kind == 1 ? BC_C_MERCURY : BC_C_FAMILIAR;
        }
        check(got == want.center, "card", round, got, want.center);
        check(key_sum() == want_keys, "key table", round, pr_key_count(), 0);
    }
    printf("%s create_card against core/balapool.c: %d checks, %d wrong\n", g_failures ? "FAIL" : "PASS", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
