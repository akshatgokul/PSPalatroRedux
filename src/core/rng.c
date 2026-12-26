#include "rng.h"

// core/rng.c - what is left of the old stream RNG, for the callers that do not use the game's own keys yet.
// Each stream is a private key of core/ljrng, so its state is saved with the run and moves no other draw.

#include <stdio.h>
#include "ljrng.h"

void rng_set_seed(const char *seed) { pr_set_seed(seed); }
const char *rng_get_seed() { return pr_get_seed(); }

static double rng_next(int stream)
{
    char key[16];
    snprintf(key, sizeof(key), "port_rng%d", stream);
    return pseudorandom(key);
}

int rng_range(int stream, int min, int max)
{
    if (max < min) return min;
    if (max == min) return min;

    return min + (int)(rng_next(stream) * ((double)max - min + 1.0));
}

double rng_double(int stream, double min, double max)
{
    if (max <= min) return min;

    return min + rng_next(stream) * (max - min);
}

bool rng_chance(int stream, int num, int den)
{
    if (num <= 0) return false;
    if (num >= den) return true;

    return rng_range(stream, 0, den - 1) < num;
}
