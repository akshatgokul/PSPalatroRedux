// Capacity limits of core/ljrng and core/balapool: big enough for a very long run, and loud when hit.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/balapool.h"
#include "core/ljrng.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL limits.c:%d: %s\n", __LINE__, #x); exit(1); } } while (0)

static BalaState st;

static void start(void)
{
    bala_init(&st, 0, 1);
    bala_start_run(&st, "ABCD1234");
}

// Every blind played, 4 rerolls per shop, both packs opened, nothing bought.
static void endless(void)
{
    start();
    while (st.ante <= 100)
    {
        for (int blind = 0; blind < 3; blind++)
        {
            char key[32];
            snprintf(key, sizeof(key), "nr%d", st.ante);
            bala_shuffle_deck(&st, key);
            bala_end_round(&st, blind == 2);
            snprintf(key, sizeof(key), "cashout%d", st.ante);
            bala_shuffle_deck(&st, key);
            bala_enter_shop(&st);
            for (int i = 0; i < 4; i++) bala_reroll_shop(&st);
            for (int i = 0; i < 2; i++)
            {
                BalaCard cards[BALA_MAX_PACK];
                int n = bala_open_pack(&st, st.packs[i], cards);
                while (n-- > 0) bala_card_removed(&st, cards[n].center);
            }
            bala_leave_shop(&st);
        }
        bala_next_blind_tags(&st);
        bala_next_boss(&st);
        for (int i = 0; i < 3; i++) bala_roll_visible_hand(&st, "orbital");
    }
    CHECK(!bala_overflowed(&st));
    printf("endless: ante 100 beaten with %d keys\n", pr_key_count());
}

static void save_api(void)
{
    static struct { char key[64]; double val; } saved[8192];
    const char *key;
    double val;
    int n = pr_key_count();     // the endless run's table
    CHECK(n > 1024 && !pr_key_at(n, &key, &val) && !pr_key_at(-1, &key, &val));
    for (int i = 0; i < n; i++)
    {
        CHECK(pr_key_at(i, &key, &val) && strlen(key) < sizeof(saved[i].key));
        strcpy(saved[i].key, key);
        saved[i].val = val;
    }
    double next = pseudoseed(saved[n - 1].key);
    pr_set_seed("ABCD1234");
    CHECK(pr_key_count() == 0);
    for (int i = 0; i < n; i++) pr_key_set(saved[i].key, saved[i].val);
    CHECK(pr_key_count() == n);
    for (int i = 0; i < n; i++) CHECK(pr_key_at(i, &key, &val) && strcmp(key, saved[i].key) == 0 && val == saved[i].val);
    CHECK(pseudoseed(saved[n - 1].key) == next);
}

static void long_keys(void)
{
    char a[201], b[201];
    memset(a, 'x', 200);
    a[200] = '\0';
    strcpy(b, a);
    b[199] = 'y';               // differs only at the very end
    pr_set_seed("ABCD1234");
    double first = pseudoseed(a);
    CHECK(pseudoseed(b) != first && pr_key_count() == 2);
    CHECK(pseudoseed(a) != first && pr_key_count() == 2 && !pr_overflowed());
}

static void fill_table(void)
{
    char key[32];
    for (int i = 0; !pr_overflowed(); i++)
    {
        CHECK(i < 100000);
        snprintf(key, sizeof(key), "filler%d", i);
        pr_key_set(key, 0.5);
    }
}

static void full_table(void)
{
    start();
    double want = pseudoseed("unseen");
    start();
    CHECK(!bala_overflowed(&st));
    fill_table();
    CHECK(bala_overflowed(&st));
    CHECK(pseudoseed("unseen") == want);    // still the right first draw, never a silent 0

    // Shops on a full table must end; the old code looped forever here.
    for (int i = 0; i < 50; i++)
    {
        st.ante = 33 + i;
        bala_end_round(&st, true);
        bala_enter_shop(&st);
        bala_leave_shop(&st);
    }
    CHECK(bala_overflowed(&st));
    start();
    CHECK(!bala_overflowed(&st));           // a new run starts clean
}

// Give every resample key one state, so each retry picks the same voucher.
static int stuck_voucher(double val)
{
    char key[40];
    pr_key_set("Voucher1", val);
    for (int i = 2; i <= 6000; i++)
    {
        snprintf(key, sizeof(key), "Voucher1_resample%d", i);
        pr_key_set(key, val);
    }
    return bala_get_next_voucher_key(&st, false);
}

static void stuck_resample(void)
{
    int first;
    double val = 0;
    do                                      // find a state that picks an available voucher
    {
        val += 0.01;
        CHECK(val < 1);
        start();
        first = stuck_voucher(val);
    } while (bala_overflowed(&st));
    st.used_vouchers[first] = 1;            // now that voucher is UNAVAILABLE
    int got = stuck_voucher(val);
    CHECK(bala_overflowed(&st) && got >= 0 && got != first);
}

static void card_and_tag_limits(void)
{
    start();
    BalaCard card = st.cards[0];
    while (st.card_count < BALA_MAX_CARDS) bala_card_taken(&st, &card);
    CHECK(BALA_MAX_CARDS > 512 && st.deck_count == BALA_MAX_CARDS && !bala_overflowed(&st));
    bala_card_taken(&st, &card);
    CHECK(st.card_count == BALA_MAX_CARDS && bala_overflowed(&st));

    start();
    for (int i = 0; i < BALA_MAX_TAGS; i++) bala_add_tag(&st, BTAG_DOUBLE);
    CHECK(BALA_MAX_TAGS >= 64 && st.tag_count == BALA_MAX_TAGS && !bala_overflowed(&st));
    bala_add_tag(&st, BTAG_DOUBLE);
    CHECK(st.tag_count == BALA_MAX_TAGS && bala_overflowed(&st));

    start();
    st.voucher = BC_V_BLANK;
    for (int i = 0; i < BALA_MAX_TAGS; i++) bala_add_tag(&st, BTAG_VOUCHER);
    bala_enter_shop(&st);
    CHECK(st.shop_voucher_count == BALA_MAX_VOUCHERS && !bala_overflowed(&st));
    bala_add_voucher_tag(&st);
    CHECK(bala_overflowed(&st));
}

int main(void)
{
    endless();
    save_api();
    long_keys();
    full_table();
    stuck_resample();
    card_and_tag_limits();
    puts("limits passed");
    return 0;
}
