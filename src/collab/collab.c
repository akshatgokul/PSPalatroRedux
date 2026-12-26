#include "collab.h"
#include "../core/flow.h"

struct CollabSelection g_collab_selection;

const int g_collab_suits[COLLAB_SUITS] = { CARD_SUIT_SPADES, CARD_SUIT_HEARTS, CARD_SUIT_CLUBS, CARD_SUIT_DIAMONDS };

// Text is the Lua's, in ASCII (the port's font atlas has no copyright sign or curly quotes), with
// the line breaks moved where a line would not fit the 464 px credits panel.
const struct CollabDef g_collabs[COLLAB_COUNT] = {
    // Spades
    { "collab_TW", "The Witcher", CARD_SUIT_SPADES, NULL, NULL,
      { "(c) 2024 CD PROJEKT S.A. All rights reserved. CD PROJEKT,",
        "the CD PROJEKT logo, The Witcher and The Witcher Logo,",
        "Geralt, Geralt of Rivia and Yennefer are trademarks and/or",
        "registered trademarks of CD PROJEKT S.A. in the US and/or",
        "other countries. The Witcher game is set in the universe",
        "created by Andrzej Sapkowski in his series of books." } },
    { "collab_CYP", "Cyberpunk 2077", CARD_SUIT_SPADES, NULL, NULL,
      { "Cyberpunk 2077 (c) 2024 CD PROJEKT S.A. All rights reserved." } },
    { "collab_SK", "Shovel Knight", CARD_SUIT_SPADES, "Neato", "twitch.tv/neato",
      { "Shovel Knight (c) 2024 Yacht Club Games, LLC. All Rights Reserved." } },
    { "collab_DS", "Don't Starve", CARD_SUIT_SPADES, NULL, NULL,
      { "\"KLEI\" \"DON'T STARVE\" (c) 2024 All Rights Reserved",
        "Klei Entertainment 2024" } },
    { "collab_AC", "Assassin's Creed", CARD_SUIT_SPADES, "Franek", NULL,
      { "Assassin's Creed (c) 2025 Ubisoft Entertainment.",
        "All Rights Reserved." } },
    { "collab_STP", "Slay the Princess", CARD_SUIT_SPADES, "Franek", NULL,
      { "Slay the Princess (c) 2025 Black Tabby Games. All Rights Reserved.",
        "\"SLAY THE PRINCESS\" - Canadian Trademark App: 2351515",
        "SLAY THE PRINCESS LOGO - Canadian Trademark App: 2351516",
        "\"BLACK TABBY GAMES\" - Canadian Trademark App: 2351514" } },
    // Hearts
    { "collab_AU", "Among Us", CARD_SUIT_HEARTS, NULL, NULL,
      { "Among Us (c) 2024 Innersloth LLC. All Rights Reserved." } },
    { "collab_TBoI", "The Binding of Isaac", CARD_SUIT_HEARTS, "Neato", "twitch.tv/neato",
      { "The Binding of Isaac is copyright McMillen Games, Inc.",
        "All Rights Reserved" } },
    { "collab_CL", "Cult of the Lamb", CARD_SUIT_HEARTS, NULL, NULL,
      { "Cult of the Lamb (c) 2024 Massive Monster All Rights Reserved" } },
    { "collab_D2", "Divinity Original Sin 2", CARD_SUIT_HEARTS, NULL, NULL,
      { "(c)2024 Larian Studios. Larian Studios, Divinity, Divinity: Original Sin",
        "and the Larian Studios logo are registered trademarks of Larian",
        "Studios Games Limited affiliates. All rights reserved." } },
    { "collab_CR", "Critical Role", CARD_SUIT_HEARTS, "Grace Berrios", "@lassflores",
      { "2025 (c) Gilmore's Glorious Goods LLC. All Rights Reserved. Critical",
        "Role, Vox Machina, Mighty Nein, Bells Hells, character names,",
        "associated logos and images are all trademarks of Critical Role",
        "LLC.\"" } },
    { "collab_BUG", "Bugsnax", CARD_SUIT_HEARTS, "Neato", "twitch.tv/neato",
      { "(c) 2025 Bugsnax (c) Young Horses Inc. All Rights Reserved." } },
    // Clubs
    { "collab_VS", "Vampire Survivors", CARD_SUIT_CLUBS, NULL, NULL,
      { NULL } },
    { "collab_STS", "Slay the Spire", CARD_SUIT_CLUBS, "Neato", "twitch.tv/neato",
      { "Slay the Spire (c)2024 Mega Crit Games, LLC. All Rights Reserved." } },
    { "collab_PC", "Potion Craft", CARD_SUIT_CLUBS, NULL, NULL,
      { "Potion Craft (c) 2024 tinyBuild, LLC. All Rights Reserved." } },
    { "collab_WF", "Warframe", CARD_SUIT_CLUBS, NULL, NULL,
      { "Warframe (c)2024 Digital Extremes Ltd. All rights reserved.",
        "Warframe and the Warframe logo are registered trademarks of",
        "Digital Extremes Ltd." } },
    { "collab_FO", "Vault-Tec", CARD_SUIT_CLUBS, "Franek", NULL,
      { "(c) 2025 ZeniMax.  ZeniMax and Bethesda Game Studios",
        "are trademarks of the ZeniMax group of companies.",
        "All rights reserved." } },
    { "collab_DBD", "Dead by Daylight", CARD_SUIT_CLUBS, NULL, NULL,
      { "(c) 2015-2025 and BEHAVIOUR, DEAD BY DAYLIGHT and other related",
        "trademarks and logos belong to Behaviour Interactive Inc. All",
        "rights reserved." } },
    // Diamonds
    { "collab_DTD", "Dave the Diver", CARD_SUIT_DIAMONDS, NULL, NULL,
      { "Dave the Diver (c) Mintrocket. All Rights Reserved." } },
    { "collab_SV", "Stardew Valley", CARD_SUIT_DIAMONDS, "ConcernedApe", NULL,
      { "\"Stardew Valley\" is a trademark of ConcernedApe LLC. All Rights",
        "Reserved" } },
    { "collab_EG", "Enter the Gungeon", CARD_SUIT_DIAMONDS, NULL, NULL,
      { "Enter the Gungeon (c) 2024 Devolver Digital Inc.All Rights Reserved." } },
    { "collab_XR", "1000xRESIST", CARD_SUIT_DIAMONDS, NULL, NULL,
      { NULL } },
    { "collab_C7", "Civilization VII", CARD_SUIT_DIAMONDS, NULL, NULL,
      { "CIVILIZATION Licensed Assets Courtesy of 2K Games, Inc.",
        "(c) 2025 Take-Two Interactive Software, Inc. and its subsidiaries." } },
    { "collab_R", "Rust", CARD_SUIT_DIAMONDS, NULL, NULL,
      { "Rust (c) 2025 Facepunch Studios Ltd. All Rights Reserved." } },
};

int collab_at(int suit, int option)
{
    if (option < 1 || option >= COLLAB_OPTIONS) return COLLAB_NONE;
    for (int page = 0; page < COLLAB_SUITS; page++)
    {
        if (g_collab_suits[page] == suit) return page * COLLAB_PER_SUIT + option - 1;
    }
    return COLLAB_NONE;
}

int collab_selected_option(const struct CollabSelection *sel, int suit)
{
    for (int option = 1; option < COLLAB_OPTIONS; option++)
    {
        if (!strcmp(sel->id[suit], g_collabs[collab_at(suit, option)].id)) return option;
    }
    return 0;
}

void collab_select(struct CollabSelection *sel, int suit, int option)
{
    int collab = collab_at(suit, option);
    snprintf(sel->id[suit], COLLAB_ID_SIZE, "%s", collab == COLLAB_NONE ? "default" : g_collabs[collab].id);
}

void collab_select_all(struct CollabSelection *sel, int option)
{
    for (int suit = 0; suit < COLLAB_SUITS; suit++) collab_select(sel, suit, option);
}

int collab_face_cell(int rank)
{
    return rank >= CARD_RANK_JACK && rank <= CARD_RANK_KING ? rank - CARD_RANK_JACK : -1;
}

bool collab_texture_path(int collab, bool high_contrast, char *out, size_t size)
{
    if (collab < 0 || collab >= COLLAB_COUNT) return false;
    int n = snprintf(out, size, "resources/textures/1x/collabs/%s_%d.png", g_collabs[collab].id, high_contrast ? 2 : 1);
    return n > 0 && (size_t)n < size;
}

uint32_t collab_wanted(const struct CollabSelection *sel, int page_suit)
{
    uint32_t mask = 0;
    for (int suit = 0; suit < COLLAB_SUITS; suit++)
    {
        int selected = collab_selected_option(sel, suit);
        for (int option = 1; option < COLLAB_OPTIONS; option++)
        {
            if (option == selected || suit == page_suit) mask |= 1u << collab_at(suit, option);
        }
    }
    return mask;
}

static const char *const g_ini_keys[COLLAB_SUITS] = { "collab_hearts", "collab_clubs", "collab_diamonds", "collab_spades" };

const char *collab_ini_key(int suit)
{
    return g_ini_keys[suit];
}

const char *collab_ini_value(const struct CollabSelection *sel, int suit)
{
    return sel->id[suit][0] != '\0' ? sel->id[suit] : "default";
}

bool collab_ini_read(struct CollabSelection *sel, const char *key, const char *value)
{
    for (int suit = 0; suit < COLLAB_SUITS; suit++)
    {
        if (strcmp(key, g_ini_keys[suit]) != 0) continue;
        snprintf(sel->id[suit], COLLAB_ID_SIZE, "%s", value);
        return true;
    }
    return false;
}

int collab_grid_move(int option, int dx, int dy)
{
    int row = option / COLLAB_GRID_COLS, col = option % COLLAB_GRID_COLS;
    int rows = (COLLAB_OPTIONS + COLLAB_GRID_COLS - 1) / COLLAB_GRID_COLS;
    row = flow_wrap(row, dy, rows);
    int cells = MIN(COLLAB_GRID_COLS, COLLAB_OPTIONS - row * COLLAB_GRID_COLS);
    return row * COLLAB_GRID_COLS + flow_wrap(MIN(col, cells - 1), dx, cells);
}
