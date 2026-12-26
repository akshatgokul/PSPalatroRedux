#pragma once

// core/profile.h — cumulative stats kept in profile.dat across runs.
// Same container as save.dat: magic + version + payload + FNV-1a checksum.

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "state.h"

// v2 added joker_stake_won; a v1 file still loads (nothing won yet)
#define PROFILE_VERSION 2
#define PROFILE_FILE_SIZE_V1 (8 + 4 + 16 + 4)
#define PROFILE_FILE_SIZE (PROFILE_FILE_SIZE_V1 + JOKER_TYPE_COUNT)

struct Profile
{
    uint32_t runs;
    uint32_t wins;
    uint32_t best_ante;
    uint32_t stake_unlocked;    // highest stake a run may start on without Unlock All
    uint8_t joker_stake_won[JOKER_TYPE_COUNT];  // highest stake won with this joker, plus one (0 = none)
};

void profile_init(struct Profile *profile);

// Count a finished run. A win on stake N unlocks N+1 (up to the last stake).
void profile_record_run(struct Profile *profile, bool won, int ante, int stake);

// An unseeded, non-challenge win was reached holding `jokers` (misc_functions.lua:1047 set_joker_win).
void profile_record_joker_wins(struct Profile *profile, const struct Jokers *jokers, int stake);

// Record the ante reached by a run that was already counted (Endless Mode after a win).
void profile_note_ante(struct Profile *profile, int ante);

bool profile_serialize(const struct Profile *profile, uint8_t *buffer, size_t buffer_size);
bool profile_deserialize(struct Profile *profile, const uint8_t *buffer, size_t buffer_size);

// A missing or invalid file leaves `profile` freshly initialised and returns false.
bool profile_save(const struct Profile *profile, const char *path);
bool profile_load(struct Profile *profile, const char *path);
