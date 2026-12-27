#include "profile.h"

#include <stdio.h>
#include <string.h>

#include "challenges.h"
#include "decks.h"
#include "save.h"
#include "state.h"

static const char PROFILE_MAGIC[8] = { 'P', 'S', 'P', 'L', 'P', 'R', 'O', 'F' };

static bool get_bit(const uint8_t *bits, int i) { return i >= 0 && (bits[i / 8] >> (i % 8) & 1) != 0; }
static void set_bit(uint8_t *bits, int i) { bits[i / 8] |= (uint8_t)(1u << (i % 8)); }

void profile_init(struct Profile *profile)
{
    memset(profile, 0, sizeof(*profile));
    for (int i = 0; i < BC_COUNT; i++)
        if (!bala_centers[i].starts_locked) set_bit(profile->unlocked, i);
    set_bit(profile->discovered, BC_B_RED);
    set_bit(profile->discovered, BC_J_JOKER);
}

void profile_unlock_all(struct Profile *profile)
{
    memset(profile->unlocked, 0xFF, sizeof(profile->unlocked));
    memset(profile->discovered, 0xFF, sizeof(profile->discovered));
    profile->tags_discovered = (1u << TAG_TYPE_COUNT) - 1;
    profile->blinds_discovered = (1u << GAME_BLIND_TYPE_COUNT) - 1;
    profile->challenges_open = CHALLENGE_COUNT;
    profile->all_unlocked = 1;
}

bool profile_is_unlocked(const struct Profile *profile, int center) { return get_bit(profile->unlocked, center); }
bool profile_is_discovered(const struct Profile *profile, int center) { return get_bit(profile->discovered, center); }

int profile_winning_decks(const struct Profile *profile)
{
    int n = 0;
    for (int i = 0; i < DECK_TYPE_COUNT; i++) n += profile->deck_stake_won[i] > 0;
    return n;
}

// misc_functions.lua:1106 set_challenge_unlock
static void open_challenges(struct Profile *profile)
{
    if (profile->all_unlocked) return;
    if (profile->challenges_open > 0)
    {
        int done = 0;
        for (int i = 0; i < CHALLENGE_COUNT; i++) done += profile->challenges_done >> i & 1;
        profile->challenges_open = (uint8_t)MIN(CHALLENGE_COUNT, done + PROFILE_CHALLENGE_STEP);
    }
    else if (profile_winning_decks(profile) >= PROFILE_CHALLENGE_DECKS) profile->challenges_open = PROFILE_CHALLENGE_STEP;
}

void profile_note_ante(struct Profile *profile, int ante)
{
    if (ante > 0 && (uint32_t)ante > profile->best_ante) profile->best_ante = (uint32_t)ante;
}

void profile_record_run(struct Profile *profile, bool won, int ante, int deck, int stake)
{
    profile->runs++;
    profile_note_ante(profile, ante);
    if (!won) return;
    profile->wins++;
    profile->deck_stake_won[deck] = MAX(profile->deck_stake_won[deck], (uint8_t)(stake + 1));
    open_challenges(profile);
}

void profile_record_challenge(struct Profile *profile, int challenge)
{
    profile->challenges_done |= 1u << challenge;
    open_challenges(profile);
}

void profile_record_joker_wins(struct Profile *profile, const struct Jokers *jokers, int stake)
{
    for (int i = 0; i < jokers->joker_count; i++)
    {
        uint8_t *won = &profile->joker_stake_won[jokers->jokers[i].type];
        *won = MAX(*won, (uint8_t)(stake + 1));
    }
}

static void put32(uint8_t *dst, uint32_t v)
{
    for (int i = 0; i < 4; i++) dst[i] = (uint8_t)(v >> (8 * i));
}

static uint32_t get32(const uint8_t *src)
{
    return (uint32_t)src[0] | ((uint32_t)src[1] << 8) | ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
}

// Every field in file order; `put` writes the profile out, otherwise it is filled from the buffer.
static uint8_t *v3_fields(struct Profile *p, uint8_t *b, bool put)
{
    uint32_t *words[] = { &p->runs, &p->wins, &p->best_ante, &p->tags_discovered, &p->blinds_discovered, &p->challenges_done };
    struct { uint8_t *data; size_t size; } bytes[] =
    {
        { p->joker_stake_won, sizeof(p->joker_stake_won) }, { p->deck_stake_won, sizeof(p->deck_stake_won) },
        { p->unlocked, sizeof(p->unlocked) }, { p->discovered, sizeof(p->discovered) },
        { &p->challenges_open, 1 }, { &p->all_unlocked, 1 }, { &p->tutorial, 1 },
    };
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]) + PROFILE_COUNTER_COUNT; i++, b += 4)
    {
        uint32_t *word = i < sizeof(words) / sizeof(words[0]) ? words[i] : &p->counters[i - sizeof(words) / sizeof(words[0])];
        if (put) put32(b, *word);
        else *word = get32(b);
    }
    for (size_t i = 0; i < sizeof(bytes) / sizeof(bytes[0]); b += bytes[i++].size)
    {
        if (put) memcpy(b, bytes[i].data, bytes[i].size);
        else memcpy(bytes[i].data, b, bytes[i].size);
    }
    return b;
}

bool profile_serialize(const struct Profile *profile, uint8_t *buffer, size_t buffer_size)
{
    if (buffer_size < PROFILE_FILE_SIZE) return false;
    struct Profile copy = *profile;
    memcpy(buffer, PROFILE_MAGIC, 8);
    put32(buffer + 8, PROFILE_VERSION);
    uint8_t *end = v3_fields(&copy, buffer + 12, true);
    put32(end, save_checksum(buffer + 12, (size_t)(end - buffer) - 12));
    return true;
}

bool profile_size_valid(size_t size)
{
    return size == PROFILE_FILE_SIZE || size == PROFILE_FILE_SIZE_V2 || size == PROFILE_FILE_SIZE_V1;
}

static bool stakes_valid(const uint8_t *won, int n)
{
    for (int i = 0; i < n; i++) if (won[i] > STAKE_COUNT) return false;
    return true;
}

bool profile_deserialize(struct Profile *profile, const uint8_t *buffer, size_t buffer_size)
{
    if (!profile_size_valid(buffer_size)) return false;
    uint32_t version = buffer_size == PROFILE_FILE_SIZE ? 3 : buffer_size == PROFILE_FILE_SIZE_V2 ? 2 : 1;
    if (memcmp(buffer, PROFILE_MAGIC, 8) != 0) return false;
    if (get32(buffer + 8) != version) return false;
    if (get32(buffer + buffer_size - 4) != save_checksum(buffer + 12, buffer_size - 16)) return false;

    struct Profile loaded;
    profile_init(&loaded);
    if (version == 3)
    {
        uint8_t copy[PROFILE_FILE_SIZE];
        memcpy(copy, buffer, sizeof(copy));
        v3_fields(&loaded, copy + 12, false);
        if (loaded.challenges_open > CHALLENGE_COUNT) return false;
    }
    else
    {
        // Owner decision: a profile from before unlocks keeps everything it could use, and has seen the tutorial.
        uint32_t stake_unlocked = get32(buffer + 24);
        if (stake_unlocked >= STAKE_COUNT) return false;
        loaded.runs = get32(buffer + 12);
        loaded.wins = get32(buffer + 16);
        loaded.best_ante = get32(buffer + 20);
        loaded.deck_stake_won[DECK_RED] = (uint8_t)stake_unlocked;      // the deck was not recorded
        memcpy(loaded.joker_stake_won, buffer + 28, buffer_size - PROFILE_FILE_SIZE_V1);
        profile_unlock_all(&loaded);
        loaded.tutorial = PROFILE_TUTORIAL_SHOP | PROFILE_TUTORIAL_BIG_BLIND | PROFILE_TUTORIAL_DONE;
    }
    if (!stakes_valid(loaded.joker_stake_won, JOKER_TYPE_COUNT) || !stakes_valid(loaded.deck_stake_won, DECK_TYPE_COUNT)) return false;
    *profile = loaded;
    return true;
}

bool profile_save(const struct Profile *profile, const char *path)
{
    uint8_t buffer[PROFILE_FILE_SIZE];
    if (!profile_serialize(profile, buffer, sizeof(buffer))) return false;

    FILE *f = fopen(path, "wb");
    if (f == NULL) return false;
    bool ok = fwrite(buffer, 1, sizeof(buffer), f) == sizeof(buffer);
    if (fclose(f) != 0) ok = false;
    return ok;
}

bool profile_load(struct Profile *profile, const char *path)
{
    profile_init(profile);

    FILE *f = fopen(path, "rb");
    if (f == NULL) return false;
    uint8_t buffer[PROFILE_FILE_SIZE + 1];
    size_t n = fread(buffer, 1, sizeof(buffer), f);   // one extra byte: a longer file is invalid
    fclose(f);

    struct Profile loaded;
    if (!profile_deserialize(&loaded, buffer, n)) return false;
    *profile = loaded;
    return true;
}
