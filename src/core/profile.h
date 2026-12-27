#pragma once

// core/profile.h — what a player keeps between runs, stored in profile.dat.
// Same container as save.dat: magic + version + payload + FNV-1a checksum.

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "pool_data.h"
#include "state.h"

// v2 added joker_stake_won, v3 unlocks, discoveries, stake wins per deck, challenges, career counters and the tutorial.
// Older files still load, with everything unlocked: that is how those versions played.
#define PROFILE_VERSION 3
#define PROFILE_CENTER_BYTES ((BC_COUNT + 7) / 8)

#define PROFILE_FILE_SIZE_V1 (8 + 4 + 16 + 4)
#define PROFILE_FILE_SIZE_V2 (PROFILE_FILE_SIZE_V1 + JOKER_TYPE_COUNT)
#define PROFILE_FILE_SIZE (8 + 4 + 12 + JOKER_TYPE_COUNT + DECK_TYPE_COUNT + 2 * PROFILE_CENTER_BYTES + 12 + 3 + 4 * PROFILE_COUNTER_COUNT + 4)

#define PROFILE_CHALLENGE_DECKS 5       // G.CHALLENGE_WINS: decks that must have won before challenges open
#define PROFILE_CHALLENGE_STEP  5       // challenges open beyond the completed ones

// G.PROFILES[].career_stats an unlock condition reads
enum ProfileCounter
{
    PROFILE_LOSSES,
    PROFILE_HANDS_PLAYED,
    PROFILE_FACES_PLAYED,
    PROFILE_CARDS_PLAYED,
    PROFILE_CARDS_DISCARDED,
    PROFILE_CARDS_SOLD,
    PROFILE_JOKERS_SOLD,
    PROFILE_SHOP_DOLLARS,
    PROFILE_REROLLS,
    PROFILE_TAROT_PACKS,
    PROFILE_PLANET_PACKS,
    PROFILE_TAROTS_BOUGHT,
    PROFILE_PLANETS_BOUGHT,
    PROFILE_CARDS_BOUGHT,       // playing cards
    PROFILE_BLANK_REDEEMS,
    PROFILE_ONE_HAND_STREAK,    // rounds in a row won with one hand
    PROFILE_INTEREST_STREAK,    // rounds in a row with interest at its cap
    PROFILE_COUNTER_COUNT
};

// G.SETTINGS.tutorial_progress.completed_parts, plus tutorial_complete
#define PROFILE_TUTORIAL_SHOP       1
#define PROFILE_TUTORIAL_BIG_BLIND  2
#define PROFILE_TUTORIAL_DONE       4

struct Profile
{
    uint32_t runs;
    uint32_t wins;
    uint32_t best_ante;
    uint8_t joker_stake_won[JOKER_TYPE_COUNT];  // highest stake won with this joker, plus one (0 = none)
    uint8_t deck_stake_won[DECK_TYPE_COUNT];    // highest stake won with this deck, plus one (0 = none)
    uint8_t unlocked[PROFILE_CENTER_BYTES];     // one bit per BC_*: only centers that start locked need it
    uint8_t discovered[PROFILE_CENTER_BYTES];
    uint32_t tags_discovered;                   // bit per TAG_*
    uint32_t blinds_discovered;                 // bit per GAME_BLIND_*
    uint32_t challenges_done;                   // bit per challenge
    uint8_t challenges_open;                    // how many of the list may be played, 0 = Challenge mode is closed
    uint8_t all_unlocked;                       // Unlock All was used
    uint8_t tutorial;                           // PROFILE_TUTORIAL_* bits
    uint32_t counters[PROFILE_COUNTER_COUNT];
};

void profile_init(struct Profile *profile);

// button_callbacks.lua:336-357
void profile_unlock_all(struct Profile *profile);

bool profile_is_unlocked(const struct Profile *profile, int center);
bool profile_is_discovered(const struct Profile *profile, int center);

int profile_winning_decks(const struct Profile *profile);

// Count a finished run that was neither seeded nor a challenge. A win on stake N opens N+1 for this deck.
void profile_record_run(struct Profile *profile, bool won, int ante, int deck, int stake);

// state_events.lua:17-22: a challenge run was won.
void profile_record_challenge(struct Profile *profile, int challenge);

// An unseeded, non-challenge win was reached holding `jokers` (misc_functions.lua:1047 set_joker_win).
void profile_record_joker_wins(struct Profile *profile, const struct Jokers *jokers, int stake);

// Record the ante reached by a run that is not counted otherwise.
void profile_note_ante(struct Profile *profile, int ante);

bool profile_serialize(const struct Profile *profile, uint8_t *buffer, size_t buffer_size);
bool profile_deserialize(struct Profile *profile, const uint8_t *buffer, size_t buffer_size);
bool profile_size_valid(size_t size);       // of any version that still loads

// A missing or invalid file leaves `profile` freshly initialised and returns false.
bool profile_save(const struct Profile *profile, const char *path);
bool profile_load(struct Profile *profile, const char *path);
