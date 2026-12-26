#pragma once

// collab/collab_ui.h — collab sheets in texture memory, the in-game face-card hook and the
// Customize Deck screen (variant C: one page per suit, a grid of its 7 options, a 13-rank strip).

#include "collab.h"

// Loads the selected sheets. Call once, after the deck sheet is loaded and the archive is open.
void collab_init(void);

// Draws the collab front of a J/Q/K. False = no collab for this card (or its sheet is missing):
// draw the normal deck sprite.
bool collab_draw_face(int suit, int rank, float x, float y, float w, float h, uint32_t tint, float angle);

void collab_picker_open(void);
bool collab_picker_update(void);    // false when the player leaves the screen
void collab_picker_draw(void);
