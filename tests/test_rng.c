// tests/test_rng.c — seeded determinism and stream separation.

#include "tests.h"
#include "../src/core/rng.h"
#include "../src/core/ljrng.h"

// 30 bits of a stream's next draw
static int next(int stream) { return rng_range(stream, 0, (1 << 30) - 1); }

int test_rng(void)
{
    g_test_failures = 0;

    // ---------- determinism ----------
    {
        rng_set_seed("GLMTEST");

        int first[32];
        for (int i = 0; i < 32; i++)
        {
            first[i] = next(i % RNG_STREAM_COUNT);
        }

        rng_set_seed("GLMTEST");
        for (int i = 0; i < 32; i++)
        {
            TEST_ASSERT_EQ_INT(next(i % RNG_STREAM_COUNT), (int)first[i]);
        }
    }

    // ---------- different seeds diverge ----------
    {
        rng_set_seed("AAAAAAA1");
        int a = next(RNG_STREAM_OTHER);
        int b = next(RNG_STREAM_OTHER);
        rng_set_seed("AAAAAAA2");
        int c = next(RNG_STREAM_OTHER);
        TEST_ASSERT(a != c);
        TEST_ASSERT(b != next(RNG_STREAM_OTHER) || a != b);
    }

    // ---------- stream separation ----------
    {
        rng_set_seed("STREAMS");

        // consume the joker stream heavily
        for (int i = 0; i < 100; i++)
        {
            (void)next(RNG_STREAM_JOKER);
            (void)rng_range(RNG_STREAM_JOKER, 0, 999);
        }

        int event_a = next(RNG_STREAM_EVENT);

        // reset and consume nothing from joker
        rng_set_seed("STREAMS");
        int event_b = next(RNG_STREAM_EVENT);

        TEST_ASSERT_EQ_INT((int)event_a, (int)event_b);
    }

    // ---------- range bounds ----------
    {
        rng_set_seed("BOUNDS");
        for (int i = 0; i < 1000; i++)
        {
            int v = rng_range(RNG_STREAM_OTHER, -3, 7);
            TEST_ASSERT(v >= -3 && v <= 7);
        }
        TEST_ASSERT_EQ_INT(rng_range(RNG_STREAM_OTHER, 5, 5), 5);
    }

    // ---------- chance ----------
    {
        rng_set_seed("CHANCE");

        // p=1 must always hit, p=0 never
        for (int i = 0; i < 10; i++)
        {
            TEST_ASSERT(rng_chance(RNG_STREAM_EVENT, 1, 1));
            TEST_ASSERT(!rng_chance(RNG_STREAM_EVENT, 0, 4));
        }

        // statistical sanity: 1-in-4 over 4000 rolls within +/-5%
        int hits = 0;
        for (int i = 0; i < 4000; i++)
        {
            if (rng_chance(RNG_STREAM_EVENT, 1, 4)) hits++;
        }
        TEST_ASSERT(hits > 800 && hits < 1200);
    }

    // ---------- state save/restore ----------
    {
        rng_set_seed("STATE");
        for (int i = 0; i < 10; i++) (void)next(RNG_STREAM_BLIND);

        static char names[64][32];
        double vals[64];
        int count = pr_key_count();
        for (int i = 0; i < count; i++)
        {
            const char *key;
            TEST_ASSERT(pr_key_at(i, &key, &vals[i]));
            strcpy(names[i], key);
        }

        int next_a = next(RNG_STREAM_BLIND);
        int follow_a = next(RNG_STREAM_BLIND);

        rng_set_seed("STATE");
        for (int i = 0; i < count; i++) pr_key_set(names[i], vals[i]);
        TEST_ASSERT_EQ_INT(next(RNG_STREAM_BLIND), (int)next_a);
        TEST_ASSERT_EQ_INT(next(RNG_STREAM_BLIND), (int)follow_a);
    }

    // ---------- seed accessor ----------
    {
        rng_set_seed("SEEDED");
        TEST_ASSERT_STR_EQ(rng_get_seed(), "SEEDED");
    }

    if (g_test_failures == 0) printf("test_rng: OK\n");
    return g_test_failures;
}
