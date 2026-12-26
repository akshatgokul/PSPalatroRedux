#pragma once

// core/rng.h - shim over core/ljrng, to be deleted with its last caller (see rng.c).

#include <stdbool.h>

// Independent pools so consuming one never desyncs another
// (mirrors Balatro's per-key pseudorandom pools).
enum RngStream
{
    RNG_STREAM_JOKER,        // joker pool picks
    RNG_STREAM_SHOP_TAROT,   // tarot appearances
    RNG_STREAM_SHOP_PLANET,  // planet appearances
    RNG_STREAM_BOOSTER,      // booster pack generation
    RNG_STREAM_EDITION,     // edition rolls
    RNG_STREAM_BLIND,        // boss blind selection
    RNG_STREAM_EVENT,        // in-round chance rolls
    RNG_STREAM_OTHER,        // everything else (shuffles, cosmetics, ...)
    RNG_STREAM_VOUCHER,      // voucher pool picks
    RNG_STREAM_TAG,          // tag pool picks & orbital hand rolls
    RNG_STREAM_DECK,         // deck-specific rolls (Erratic)
    RNG_STREAM_STAKE,        // stake sticker rolls (Eternal/Perishable/Rental)
    RNG_STREAM_COUNT
};

// Hash the run seed once and reset every stream. Deterministic:
// the same seed string produces the same sequence forever.
void rng_set_seed(const char *seed);

// Current run seed (set by rng_set_seed).
const char *rng_get_seed();

// Uniform integer in [min, max] (inclusive).
int rng_range(int stream, int min, int max);

// Uniform double in [min, max).
double rng_double(int stream, double min, double max);

// True with probability num/den (num <= den).
bool rng_chance(int stream, int num, int den);
