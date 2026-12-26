#pragma once

// core/ljrng.h — bit-exact port of the pieces of Balatro's RNG layer:
//   LuaJIT math.randomseed / math.random (lj_prng.c Tausworthe, period 2^223)
//   pseudohash / pseudoseed / pseudorandom from functions/misc_functions.lua
// All arithmetic is IEEE double, evaluated in the same order as the Lua source.

#include <stdint.h>
#include <stdbool.h>

// --- LuaJIT math library -------------------------------------------------
void   lj_randomseed(double d);
double lj_random(void);                    // math.random()        in [0,1)
int    lj_random_n(int n);                 // math.random(n)       in [1,n]
int    lj_random_range(int lo, int hi);    // math.random(lo, hi)  in [lo,hi]
void   lj_prng_get(uint64_t out[4]);       // raw state (for tests/debug)

// --- Balatro pseudorandom layer ------------------------------------------
double pseudohash(const char *str);

// Start a run: stores the seed string, hashed_seed and clears the key table.
void   pr_set_seed(const char *seed);
const char *pr_get_seed(void);

// pseudoseed(key): advance the per-key state and return the mixed seed.
// The key "seed" is special in the game: it returns math.random() and has no state.
double pseudoseed(const char *key);
// pseudoseed(key, predict_seed): the first value `key` has in a run with that seed. No state is read or changed.
double pseudoseed_predict(const char *key, const char *seed);

// pseudorandom(key): float in [0,1)  /  pseudorandom_int(key, lo, hi).
double pseudorandom(const char *key);
int    pseudorandom_int(const char *key, int lo, int hi);

// Same, but from an already computed seed number (the Lua `seed` is a number).
double pseudorandom_s(double seed);
int    pseudorandom_s_int(double seed, int lo, int hi);

// pseudorandom_element: index (0-based) picked from n sorted candidates.
int    pseudorandom_index(const char *key, int n);

// pseudoshuffle on an array of ints (caller pre-sorts by sort_id).
void   pseudoshuffle_int(int *list, int n, double seed);

// True once a new key did not fit in the table. Sticky until pr_set_seed: that key's state
// is lost, so every later draw of the run may differ from the game.
bool   pr_overflowed(void);

// Save/restore the per-key table (core/save.c).
int    pr_key_count(void);
bool   pr_key_at(int i, const char **key, double *val);
void   pr_key_set(const char *key, double val);
