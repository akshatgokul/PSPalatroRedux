#include "ljrng.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- LuaJIT Tausworthe PRNG (lj_prng.c / lib_math.c) --------------------

static uint64_t g_u[4];

typedef union { uint64_t u64; double d; } U64double;

#define TW223_GEN(z, r, i, k, q, s) \
    z = g_u[i]; \
    z = (((z << q) ^ z) >> (k - s)) ^ ((z & ((uint64_t)(int64_t)-1 << (64 - k))) << s); \
    r ^= z; g_u[i] = z;

static uint64_t prng_u64(void)
{
    uint64_t z, r = 0;
    TW223_GEN(z, r, 0, 63, 31, 18)
    TW223_GEN(z, r, 1, 58, 19, 28)
    TW223_GEN(z, r, 2, 55, 24, 7)
    TW223_GEN(z, r, 3, 47, 21, 8)
    return r;
}

void lj_randomseed(double d)
{
    uint32_t r = 0x11090601u;
    // A NaN seed (pseudohash hit exactly 0, e.g. Erratic on 7LB2WVPK) must carry LuaJIT's
    // NaN bits; strtod and soft-float produce other payloads. Test the bits: -Ofast drops isnan().
    // Not yet verified on a PSP: its soft-float could also rewrite the NaN in `d * PI + e` below, and
    // its snprintf/strtod could round differently in pseudoseed. Run prims.c and an Erratic 7LB2WVPK there.
    U64double nb;
    nb.d = d;
    if ((nb.u64 & 0x7fffffffffffffffULL) > 0x7ff0000000000000ULL)
    {
        nb.u64 = 0x7ff8000000000000ULL;
        d = nb.d;
    }
    for (int i = 0; i < 4; i++)
    {
        U64double u;
        uint32_t m = 1u << (r & 255);
        r >>= 8;
        d = d * 3.14159265358979323846 + 2.7182818284590452354;
        u.d = d;
        if (u.u64 < m) u.u64 += m;
        g_u[i] = u.u64;
    }
    for (int i = 0; i < 10; i++) (void)prng_u64();
}

double lj_random(void)
{
    U64double u;
    u.u64 = (prng_u64() & 0x000fffffffffffffULL) | 0x3ff0000000000000ULL;
    return u.d - 1.0;
}

int lj_random_n(int n)
{
    return (int)(floor(lj_random() * (double)n) + 1.0);
}

int lj_random_range(int lo, int hi)
{
    return (int)(floor(lj_random() * ((double)hi - (double)lo + 1.0)) + (double)lo);
}

void lj_prng_get(uint64_t out[4])
{
    for (int i = 0; i < 4; i++) out[i] = g_u[i];
}

// ---- Balatro pseudorandom layer -----------------------------------------

// Lua's key table is unbounded, so this one doubles when it is full. A run to Ante 9 uses about 300 keys.
#define PR_FIRST_KEYS 1024                      // power of two
// shortcut: 65536 keys take about 3 MB of the PSP's memory, over 1500 antes that reroll and open every pack
#define PR_LAST_KEYS  65536

static double   *g_vals;                        // in creation order, like g_key_at
static uint32_t *g_key_at;                      // offset of the key in g_key_text
static char     *g_key_text;
static uint32_t *g_slots;                       // open addressing: key index + 1, 0 = free
static uint32_t g_max_keys;                     // twice as many slots
static uint32_t g_text_size, g_text_used;
static int g_nkeys;
static bool g_overflowed;
static char g_seed[32];
static double g_hashed_seed;

// Lua's % on doubles is a - floor(a/b)*b.
static double lua_mod1(double a)
{
    return a - floor(a / 1.0) * 1.0;
}

// pseudohash(a..b), without a buffer that could cut a long key.
static double pseudohash2(const char *a, const char *b)
{
    const double PI = 3.14159265358979323846;
    double num = 1.0;
    int na = (int)strlen(a), n = na + (int)strlen(b);
    for (int i = n; i >= 1; i--)
    {
        unsigned char ch = i > na ? b[i - na - 1] : a[i - 1];
        double x = (1.1239285023 / num) * (double)ch;
        double y = x * PI;
        double z = PI * (double)i;
        num = lua_mod1(y + z);
    }
    return num;
}

double pseudohash(const char *str) { return pseudohash2(str, ""); }

static uint32_t find_slot(const char *key);

static bool grow_keys(void)
{
    uint32_t max = g_max_keys > 0 ? g_max_keys * 2 : PR_FIRST_KEYS;
    if (max > PR_LAST_KEYS) return false;
    void *p;
    if ((p = realloc(g_vals, max * sizeof(*g_vals))) == NULL) return false;
    g_vals = p;
    if ((p = realloc(g_key_at, max * sizeof(*g_key_at))) == NULL) return false;
    g_key_at = p;
    if ((p = calloc(max * 2, sizeof(*g_slots))) == NULL) return false;
    free(g_slots);
    g_slots = p;
    g_max_keys = max;
    for (int i = 0; i < g_nkeys; i++) g_slots[find_slot(&g_key_text[g_key_at[i]])] = i + 1;
    return true;
}

static bool grow_text(size_t need)
{
    uint32_t size = g_text_size > 0 ? g_text_size * 2 : PR_FIRST_KEYS * 24;
    while (size - g_text_used < need) size *= 2;
    void *p = realloc(g_key_text, size);
    if (p == NULL) return false;
    g_key_text = p;
    g_text_size = size;
    return true;
}

void pr_set_seed(const char *seed)
{
    strncpy(g_seed, seed, sizeof(g_seed) - 1);
    g_seed[sizeof(g_seed) - 1] = '\0';
    g_nkeys = 0;
    g_text_used = 0;
    g_overflowed = false;
    if (g_max_keys > 0) memset(g_slots, 0, g_max_keys * 2 * sizeof(*g_slots));
    g_hashed_seed = pseudohash(g_seed);
}

const char *pr_get_seed(void) { return g_seed; }

bool pr_overflowed(void) { return g_overflowed; }

// The slot holding key, or the free slot where it belongs. Half the slots are always free.
static uint32_t find_slot(const char *key)
{
    if (g_max_keys == 0) grow_keys();           // first use
    uint32_t h = 2166136261u;                   // FNV-1a
    for (const char *p = key; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    h &= g_max_keys * 2 - 1;
    while (g_slots[h] && strcmp(&g_key_text[g_key_at[g_slots[h] - 1]], key) != 0) h = (h + 1) & (g_max_keys * 2 - 1);
    return h;
}

void pr_key_set(const char *key, double val)
{
    uint32_t slot = find_slot(key);
    if (!g_slots[slot])
    {
        size_t size = strlen(key) + 1;
        if (((uint32_t)g_nkeys >= g_max_keys && !grow_keys()) || (size > g_text_size - g_text_used && !grow_text(size)))
        {
            g_overflowed = true;        // PR_LAST_KEYS or out of memory
            return;
        }
        slot = find_slot(key);          // the table may have grown
        memcpy(&g_key_text[g_text_used], key, size);
        g_key_at[g_nkeys] = g_text_used;
        g_text_used += size;
        g_slots[slot] = ++g_nkeys;
    }
    g_vals[g_slots[slot] - 1] = val;
}

int pr_key_count(void) { return g_nkeys; }

bool pr_key_at(int i, const char **key, double *val)
{
    if (i < 0 || i >= g_nkeys) return false;
    *key = &g_key_text[g_key_at[i]];
    *val = g_vals[i];
    return true;
}

static double advance(double v)
{
    char s[64];
    snprintf(s, sizeof(s), "%.13f", lua_mod1(2.134453429141 + v * 1.72431234));
    return fabs(strtod(s, NULL));
}

double pseudoseed_predict(const char *key, const char *seed)
{
    return (advance(pseudohash2(key, seed)) + pseudohash(seed)) / 2.0;
}

double pseudoseed(const char *key)
{
    if (strcmp(key, "seed") == 0) return lj_random();

    uint32_t slot = find_slot(key);
    double v = advance(g_slots[slot] ? g_vals[g_slots[slot] - 1] : pseudohash2(key, g_seed));
    pr_key_set(key, v);     // when full: flags the overflow, and this draw is still the right one
    return (v + g_hashed_seed) / 2.0;
}

double pseudorandom_s(double seed)
{
    lj_randomseed(seed);
    return lj_random();
}

int pseudorandom_s_int(double seed, int lo, int hi)
{
    lj_randomseed(seed);
    return lj_random_range(lo, hi);
}

double pseudorandom(const char *key) { return pseudorandom_s(pseudoseed(key)); }

int pseudorandom_int(const char *key, int lo, int hi)
{
    return pseudorandom_s_int(pseudoseed(key), lo, hi);
}

int pseudorandom_index(const char *key, int n)
{
    lj_randomseed(pseudoseed(key));
    return lj_random_n(n) - 1;
}

void pseudoshuffle_int(int *list, int n, double seed)
{
    lj_randomseed(seed);
    for (int i = n; i >= 2; i--)
    {
        int j = lj_random_n(i);
        int t = list[i - 1];
        list[i - 1] = list[j - 1];
        list[j - 1] = t;
    }
}
