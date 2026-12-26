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

#define PR_MAX_KEYS 1024
#define PR_KEY_LEN  64

static struct { char key[PR_KEY_LEN]; double val; } g_keys[PR_MAX_KEYS];
static int g_nkeys;
static char g_seed[32];
static double g_hashed_seed;

// Lua's % on doubles is a - floor(a/b)*b.
static double lua_mod1(double a)
{
    return a - floor(a / 1.0) * 1.0;
}

double pseudohash(const char *str)
{
    const double PI = 3.14159265358979323846;
    double num = 1.0;
    int n = (int)strlen(str);
    for (int i = n; i >= 1; i--)
    {
        double a = (1.1239285023 / num) * (double)(unsigned char)str[i - 1];
        double b = a * PI;
        double c = PI * (double)i;
        num = lua_mod1(b + c);
    }
    return num;
}

void pr_set_seed(const char *seed)
{
    strncpy(g_seed, seed, sizeof(g_seed) - 1);
    g_seed[sizeof(g_seed) - 1] = '\0';
    g_nkeys = 0;
    g_hashed_seed = pseudohash(g_seed);
}

const char *pr_get_seed(void) { return g_seed; }

static int find_key(const char *key)
{
    for (int i = 0; i < g_nkeys; i++)
        if (strcmp(g_keys[i].key, key) == 0) return i;
    return -1;
}

void pr_key_set(const char *key, double val)
{
    int i = find_key(key);
    if (i < 0)
    {
        if (g_nkeys >= PR_MAX_KEYS) return;
        i = g_nkeys++;
        strncpy(g_keys[i].key, key, PR_KEY_LEN - 1);
        g_keys[i].key[PR_KEY_LEN - 1] = '\0';
    }
    g_keys[i].val = val;
}

int pr_key_count(void) { return g_nkeys; }

bool pr_key_at(int i, const char **key, double *val)
{
    if (i < 0 || i >= g_nkeys) return false;
    *key = g_keys[i].key;
    *val = g_keys[i].val;
    return true;
}

double pseudoseed(const char *key)
{
    int i = find_key(key);
    if (i < 0)
    {
        char buf[PR_KEY_LEN + sizeof(g_seed)];
        snprintf(buf, sizeof(buf), "%s%s", key, g_seed);
        pr_key_set(key, pseudohash(buf));
        i = find_key(key);
        if (i < 0) return 0.0;
    }
    char s[64];
    double v = lua_mod1(2.134453429141 + g_keys[i].val * 1.72431234);
    snprintf(s, sizeof(s), "%.13f", v);
    v = fabs(strtod(s, NULL));
    g_keys[i].val = v;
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
