// Host test of the collab core. From the repository root:
//   gcc -Wall -Wextra -msse2 -mfpmath=sse -ffp-contract=off -o test_collab.exe src/collab/test_collab.c src/collab/collab.c src/core/flow.c src/core/audio_mix.c -lm
//   ./test_collab.exe [folder with the extracted 1.0.1o game]
// With the folder, the table is also compared with the game's own Lua and sheets.

#include "collab.h"
#include "../core/flow.h"

static int g_checks, g_failed;

#define CHECK(cond) do { g_checks++; if (!(cond)) { g_failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static const char *const g_suit_names[COLLAB_SUITS] = { "Hearts", "Clubs", "Diamonds", "Spades" };

static int bit_count(uint32_t mask)
{
    int n = 0;
    for (; mask != 0; mask &= mask - 1) n++;
    return n;
}

static void test_data(void)
{
    for (int i = 0; i < COLLAB_COUNT; i++)
    {
        const struct CollabDef *def = &g_collabs[i];
        CHECK(def->suit == g_collab_suits[i / COLLAB_PER_SUIT]);
        CHECK(collab_at(def->suit, i % COLLAB_PER_SUIT + 1) == i);
        CHECK(!strncmp(def->id, "collab_", 7) && strlen(def->id) < COLLAB_ID_SIZE && def->name[0] != '\0');
        for (int j = 0; j < i; j++) CHECK(strcmp(def->id, g_collabs[j].id) != 0);
    }
    CHECK(collab_at(CARD_SUIT_HEARTS, 0) == COLLAB_NONE);
    CHECK(collab_at(CARD_SUIT_HEARTS, COLLAB_OPTIONS) == COLLAB_NONE);
}

static void test_selection(void)
{
    struct CollabSelection sel;
    memset(&sel, 0, sizeof(sel));
    for (int suit = 0; suit < COLLAB_SUITS; suit++) CHECK(collab_selected_option(&sel, suit) == 0);
    CHECK(collab_wanted(&sel, -1) == 0);

    collab_select(&sel, CARD_SUIT_CLUBS, 5);
    CHECK(!strcmp(sel.id[CARD_SUIT_CLUBS], "collab_FO"));
    CHECK(collab_selected_option(&sel, CARD_SUIT_CLUBS) == 5 && collab_selected_option(&sel, CARD_SUIT_HEARTS) == 0);

    collab_select_all(&sel, 1);
    CHECK(!strcmp(sel.id[CARD_SUIT_SPADES], "collab_TW") && !strcmp(sel.id[CARD_SUIT_HEARTS], "collab_AU"));
    CHECK(!strcmp(sel.id[CARD_SUIT_CLUBS], "collab_VS") && !strcmp(sel.id[CARD_SUIT_DIAMONDS], "collab_DTD"));
    CHECK(bit_count(collab_wanted(&sel, -1)) == 4);
    for (int suit = 0; suit < COLLAB_SUITS; suit++) CHECK(bit_count(collab_wanted(&sel, suit)) == 9);   // the memory ceiling

    collab_select_all(&sel, 0);
    CHECK(collab_wanted(&sel, -1) == 0 && !strcmp(sel.id[0], "default"));

    // a collab of another suit has no art for this one
    CHECK(collab_ini_read(&sel, "collab_spades", "collab_AU") && collab_selected_option(&sel, CARD_SUIT_SPADES) == 0);
}

static void test_faces_and_paths(void)
{
    char path[64], small[16];
    for (int rank = 0; rank < CARD_RANK_COUNT; rank++)
    {
        int cell = rank == CARD_RANK_JACK ? 0 : rank == CARD_RANK_QUEEN ? 1 : rank == CARD_RANK_KING ? 2 : -1;
        CHECK(collab_face_cell(rank) == cell);
    }
    CHECK(collab_texture_path(0, false, path, sizeof(path)) && !strcmp(path, "resources/textures/1x/collabs/collab_TW_1.png"));
    CHECK(collab_texture_path(0, true, path, sizeof(path)) && !strcmp(path, "resources/textures/1x/collabs/collab_TW_2.png"));
    CHECK(!collab_texture_path(COLLAB_NONE, false, path, sizeof(path)));
    CHECK(!collab_texture_path(COLLAB_COUNT, false, path, sizeof(path)));
    CHECK(!collab_texture_path(0, false, small, sizeof(small)));
}

// Through the real settings.ini writer: other lines stay, and an id from a newer build survives.
static void test_ini(void)
{
    struct CollabSelection sel;
    memset(&sel, 0, sizeof(sel));
    CHECK(!collab_ini_read(&sel, "high_contrast", "true"));
    CHECK(!collab_ini_read(&sel, "collab_stars", "collab_TW"));
    CHECK(collab_ini_read(&sel, "collab_hearts", "collab_FUTURE"));
    CHECK(collab_selected_option(&sel, CARD_SUIT_HEARTS) == 0);
    collab_select(&sel, CARD_SUIT_SPADES, 2);

    char a[512] = "[game]\nspeed = 3\nother_key = 1\n", b[512];
    size_t length = strlen(a);
    for (int suit = 0; suit < COLLAB_SUITS; suit++)
    {
        length = flow_ini_set(a, length, collab_ini_key(suit), collab_ini_value(&sel, suit), b, sizeof(b));
        CHECK(length > 0 && length < sizeof(b));
        memcpy(a, b, length);
    }
    a[length] = '\0';
    CHECK(!strcmp(a, "[game]\nspeed = 3\nother_key = 1\ncollab_hearts = collab_FUTURE\ncollab_clubs = default\n"
                     "collab_diamonds = default\ncollab_spades = collab_CYP\n"));

    char longest[64];
    memset(longest, 'x', sizeof(longest) - 1);
    longest[sizeof(longest) - 1] = '\0';
    CHECK(collab_ini_read(&sel, "collab_clubs", longest) && strlen(sel.id[CARD_SUIT_CLUBS]) == COLLAB_ID_SIZE - 1);
}

static void test_grid(void)
{
    CHECK(collab_grid_move(0, 1, 0) == 1 && collab_grid_move(3, 1, 0) == 0 && collab_grid_move(0, -1, 0) == 3);
    CHECK(collab_grid_move(6, 1, 0) == 4 && collab_grid_move(4, -1, 0) == 6);
    CHECK(collab_grid_move(1, 0, 1) == 5 && collab_grid_move(5, 0, 1) == 1 && collab_grid_move(5, 0, -1) == 1);
    CHECK(collab_grid_move(3, 0, 1) == 6);      // no cell under the fourth column
    for (int option = 0; option < COLLAB_OPTIONS; option++)
        for (int dx = -1; dx <= 1; dx++)
            for (int dy = -1; dy <= 1; dy++)
            {
                int to = collab_grid_move(option, dx, dy);
                CHECK(to >= 0 && to < COLLAB_OPTIONS);
            }
}

// ---- against the extracted game ---------------------------------------------

static char *read_text(const char *root, const char *file)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", root, file);
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    char *text = calloc((size_t)size + 1, 1);
    if (text != NULL && fread(text, 1, (size_t)size, f) != (size_t)size) text[0] = '\0';
    fclose(f);
    return text;
}

// The next `open`...`close` string after *p, with the curly apostrophe as ASCII; moves *p past it.
static bool next_quoted(const char **p, const char *open, char close, char *out, size_t size)
{
    const char *s = *p ? strstr(*p, open) : NULL;
    if (s == NULL) return false;
    size_t n = 0;
    for (s += strlen(open); *s != '\0' && *s != close && n < size - 1;)
    {
        if (!strncmp(s, "\xE2\x80\x99", 3)) { out[n++] = '\''; s += 3; }
        else out[n++] = *s++;
    }
    out[n] = '\0';
    *p = s + 1;
    return true;
}

static void test_against_game(const char *root)
{
    char *globals = read_text(root, "globals.lua"), *loc = read_text(root, "localization/en-us.lua");
    char *credits = read_text(root, "functions/UI_definitions.lua");
    CHECK(globals != NULL && loc != NULL && credits != NULL);
    if (globals == NULL || loc == NULL || credits == NULL) return;
    const char *options = strstr(globals, "self.COLLABS = {"), *names = strstr(loc, "collabs={");
    const char *credit_table = strstr(credits, "G.collab_credits = G.collab_credits or {");
    CHECK(options != NULL && names != NULL && credit_table != NULL);
    if (options == NULL || names == NULL || credit_table == NULL) return;

    for (int page = 0; page < COLLAB_SUITS; page++)
    {
        int suit = g_collab_suits[page];
        char header[32], text[128];
        snprintf(header, sizeof(header), "%s = {", g_suit_names[suit]);
        const char *id = strstr(options, header);
        snprintf(header, sizeof(header), "%s={", g_suit_names[suit]);
        const char *name = strstr(names, header);
        CHECK(next_quoted(&id, "'", '\'', text, sizeof(text)) && !strcmp(text, "default"));
        CHECK(next_quoted(&name, "]=\"", '"', text, sizeof(text)) && !strcmp(text, "Default"));
        printf("  %s\n", g_suit_names[suit]);
        for (int option = 1; option < COLLAB_OPTIONS; option++)
        {
            int collab = collab_at(suit, option);
            const struct CollabDef *def = &g_collabs[collab];
            CHECK(next_quoted(&id, "'", '\'', text, sizeof(text)) && !strcmp(text, def->id));
            CHECK(next_quoted(&name, "]=\"", '"', text, sizeof(text)) && !strcmp(text, def->name));
            snprintf(text, sizeof(text), "art = '%s'", def->id);
            CHECK(strstr(credit_table, text) != NULL);
            printf("    %-13s %-24s %s\n", def->id, def->name, def->artist ? def->artist : "-");

            for (int contrast = 0; contrast < 2; contrast++)
            {
                char sheet[64], path[512];
                uint8_t head[24] = { 0 };
                collab_texture_path(collab, contrast, sheet, sizeof(sheet));
                snprintf(path, sizeof(path), "%s/%s", root, sheet);
                FILE *f = fopen(path, "rb");
                CHECK(f != NULL && fread(head, 1, sizeof(head), f) == sizeof(head));
                if (f != NULL) fclose(f);
                CHECK((head[18] << 8 | head[19]) == COLLAB_SHEET_W && (head[22] << 8 | head[23]) == COLLAB_SHEET_H);
            }
        }
    }
    free(globals);
    free(loc);
    free(credits);
}

int main(int argc, char **argv)
{
    test_data();
    test_selection();
    test_faces_and_paths();
    test_ini();
    test_grid();
    if (argc > 1) test_against_game(argv[1]);
    printf("%d checks, %d failed%s\n", g_checks, g_failed, argc > 1 ? "" : " (game folder not given: Lua comparison skipped)");
    return g_failed != 0;
}
