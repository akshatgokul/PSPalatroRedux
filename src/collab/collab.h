#pragma once

// collab/collab.h — "Friends of Jimbo" collab face cards: data, selection model, sheet paths
// and the picker grid. No platform code: src/collab/test_collab.c runs it on the host.
// Data and rules are Balatro 1.0.1o: G.COLLABS (globals.lua), get_front_spriteinfo (misc_functions.lua).

#include <stddef.h>
#include "../core/state.h"

#define COLLAB_COUNT        24
#define COLLAB_SUITS        4
#define COLLAB_PER_SUIT     6
#define COLLAB_OPTIONS      (COLLAB_PER_SUIT + 1)   // option 0 is the default deck
#define COLLAB_LEGAL_LINES  6
#define COLLAB_ID_SIZE      24
#define COLLAB_NONE         (-1)

// Every sheet is 3 cells of 71x95: Jack, Queen, King.
#define COLLAB_SHEET_W      213
#define COLLAB_SHEET_H      95

struct CollabDef
{
    const char *id;             // the game's own id: settings value and sheet file name
    const char *name;
    int suit;                   // CARD_SUIT_*: the one suit it has art for
    const char *artist, *artist_link;           // NULL when the game credits nobody
    const char *legal[COLLAB_LEGAL_LINES];      // NULL-padded
};

// Six per suit, in the game's option order; suits follow g_collab_suits.
extern const struct CollabDef g_collabs[COLLAB_COUNT];
extern const int g_collab_suits[COLLAB_SUITS];  // the game's tab order: Spades, Hearts, Clubs, Diamonds

// One id per CARD_SUIT_*, like G.SETTINGS.CUSTOM_DECK.Collabs. All-zero means the default deck.
// An id this build does not know draws the default deck but is kept, so it survives a save.
struct CollabSelection
{
    char id[COLLAB_SUITS][COLLAB_ID_SIZE];
};
extern struct CollabSelection g_collab_selection;   // the live one: read from settings.ini, written by menu_save_settings

int collab_at(int suit, int option);            // index into g_collabs, COLLAB_NONE for option 0
int collab_selected_option(const struct CollabSelection *sel, int suit);
void collab_select(struct CollabSelection *sel, int suit, int option);
void collab_select_all(struct CollabSelection *sel, int option);    // the same slot in every suit

int collab_face_cell(int rank);                 // sheet column, -1 when the rank is not J/Q/K
bool collab_texture_path(int collab, bool high_contrast, char *out, size_t size);

// Bit per g_collabs entry that must be in memory: the selected ones, plus a suit's whole page
// while the picker shows it (page_suit -1 = picker closed).
uint32_t collab_wanted(const struct CollabSelection *sel, int page_suit);

// settings.ini: one "collab_<suit> = <id>" line per suit.
const char *collab_ini_key(int suit);
const char *collab_ini_value(const struct CollabSelection *sel, int suit);
bool collab_ini_read(struct CollabSelection *sel, const char *key, const char *value);  // false: not a collab key

// Picker grid, COLLAB_GRID_COLS wide; the last row is one cell short.
#define COLLAB_GRID_COLS    4
int collab_grid_move(int option, int dx, int dy);
