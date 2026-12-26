// Host test of collab_ui.c on a fake renderer, pad and archive. From the repository root:
//   gcc -Wall -Wextra -msse2 -mfpmath=sse -ffp-contract=off -DGU_NEAREST=0 -DGU_LINEAR=1 -Itests/psp_stub -Isrc -o test_collab_ui.exe src/collab/test_collab_ui.c src/collab/collab_ui.c src/collab/collab.c src/core/flow.c src/core/audio_mix.c -lm
// "test_collab_ui.exe log" prints the draw calls of a few screens instead of testing.

#include "../global.h"
#include "../draw_ui.h"
#include "collab_ui.h"

#define SLOTS 64

struct Settings g_settings;
int tex_enhancers = 0, tex_deck = 1, tex_deck2 = 2, g_current_set_texture = -1;
int font_small = 0, font_big = 0, font_huge = 0;

static char g_slot_path[SLOTS][64];     // "" = free
static char g_last_path[64];
static unsigned g_pressed;
static bool g_archive_has_collabs = true, g_log;
static int g_loads, g_stale_binds, g_dead_binds, g_offscreen, g_collab_quads;
static int g_gpu_slot = -1;
static char g_gpu_path[64];             // what the GE really samples: only a real bind updates it

static int live_sheets(void)
{
    int n = 0;
    for (int i = 3; i < SLOTS; i++) n += g_slot_path[i][0] != '\0';
    return n;
}

uint8_t *archive_load_file_entry(const char *filename, size_t *size)
{
    if (!g_archive_has_collabs) return NULL;
    snprintf(g_last_path, sizeof(g_last_path), "%s", filename);
    *size = 1;
    return malloc(1);
}

unsigned char *stbi_load_from_memory(const unsigned char *buffer, int len, int *x, int *y, int *channels, int desired);
unsigned char *stbi_load_from_memory(const unsigned char *buffer, int len, int *x, int *y, int *channels, int desired)
{
    (void)buffer; (void)len;
    *x = COLLAB_SHEET_W; *y = COLLAB_SHEET_H; *channels = desired;
    return malloc(1);
}
void stbi_image_free(void *data);
void stbi_image_free(void *data) { free(data); }

int graphics_load_texture_from_image_16bit(struct Image *image, int x, int y)
{
    (void)image; (void)x; (void)y;
    int slot = 3;
    while (g_slot_path[slot][0] != '\0') slot++;
    strcpy(g_slot_path[slot], g_last_path);
    g_loads++;
    return slot;
}
void graphics_destroy_texture(int texture) { g_slot_path[texture][0] = '\0'; }

// Same early-out as graphics.c
void graphics_set_texture(int texture, int filter)
{
    (void)filter;
    if (g_current_set_texture != texture)
    {
        g_current_set_texture = g_gpu_slot = texture;
        strcpy(g_gpu_path, texture >= 3 ? g_slot_path[texture] : "");
    }
    if (texture >= 3 && g_slot_path[texture][0] == '\0') g_dead_binds++;
    if (texture >= 3 && strcmp(g_gpu_path, g_slot_path[texture]) != 0) g_stale_binds++;
}

void graphics_draw_rotated_quad(float x, float y, float w, float h, int16_t u, int16_t v, int16_t uw, int16_t vh, uint32_t color, float angle)
{
    (void)angle;
    if (x < 0 || y < 0 || x + w > SCREEN_WIDTH || y + h > SCREEN_HEIGHT) g_offscreen++;
    if (g_current_set_texture >= 3) g_collab_quads++;
    static const char *const base[3] = { "Enhancers.png", "8BitDeck.png", "8BitDeck.png" };
    int offset = g_current_set_texture == 2 ? 7 * 71 : 0;
    if (g_log) printf("quad|%g|%g|%g|%g|%d|%d|%d|%d|%08x|%s\n", x, y, w, h, u + offset, v, uw, vh, (unsigned)color,
                      g_current_set_texture >= 3 ? g_slot_path[g_current_set_texture] + strlen("resources/textures/1x/") : base[g_current_set_texture]);
}
void graphics_draw_quad(float x, float y, float w, float h, int16_t u, int16_t v, int16_t uw, int16_t vh, uint32_t color)
{
    graphics_draw_rotated_quad(x, y, w, h, u, v, uw, vh, color, 0.0f);
}
void graphics_draw_text_center(int font, const char *text, float x, float y, float size, uint32_t color)
{
    (void)font; (void)size;
    if (g_log) printf("text|%g|%g|%08x|%s\n", x, y, (unsigned)color, text);
}
void draw_ui_rect(float x, float y, float w, float h, float r, uint32_t color)
{
    if (g_log) printf("rect|%g|%g|%g|%g|%g|%08x\n", x, y, w, h, r, (unsigned)color);
}
void draw_ui_box(float x, float y, float w, float h, uint32_t color) { draw_ui_rect(x, y, w, h, 3.0f, color); }
void draw_ui_button(float x, float y, float w, float h, uint32_t color, bool focused)
{
    if (focused) draw_ui_rect(x - 2.0f, y - 2.0f, w + 4.0f, h + 6.0f, 4.0f, UI_WHITE);
    draw_ui_box(x, y, w, h, color);
}
void draw_ui_button_icon(int icon, float x, float y, float size)
{
    if (g_log) printf("icon|%d|%g|%g|%g\n", icon, x, y, size);
}
void draw_ui_prompt_bar(const struct UiPrompt *prompts, int count)
{
    if (!g_log) return;
    printf("prompts");
    for (int i = 0; i < count; i++)
    {
        printf("|");
        for (int k = 0; k < UI_PROMPT_ICONS && prompts[i].icons[k] != UI_ICON_NONE; k++) printf("%d,", prompts[i].icons[k]);
        printf("%s", prompts[i].label);
    }
    printf("\n");
}
void audio_play_sfx(enum SfxId id, float pitch) { (void)id; (void)pitch; }
bool input_was_button_pressed(unsigned int button) { return (g_pressed & button) != 0; }

static int g_checks, g_failed;
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

// One frame of the menu loop with `button` pressed.
static bool frame(unsigned button)
{
    g_pressed = button;
    bool open = collab_picker_update();
    if (open) collab_picker_draw();
    return open;
}
static void idle(int frames) { while (frames-- > 0) frame(0); }

static const char *selected(int suit) { return collab_ini_value(&g_collab_selection, suit); }

static void print_screens(void)
{
    collab_init();
    collab_picker_open();
    idle(8);
    frame(INPUT_BUTTON_RIGHT); frame(INPUT_BUTTON_CROSS); frame(INPUT_BUTTON_RIGHT);
    g_log = true;
    printf("screen|spades\n"); frame(INPUT_BUTTON_RIGHT);
    g_log = false;
    frame(INPUT_BUTTON_RIGHT_TRIGGER); idle(8); frame(INPUT_BUTTON_DOWN);
    frame(INPUT_BUTTON_TRIANGLE);
    g_log = true;
    printf("screen|hearts_all\n"); frame(0);
    g_log = false;
    frame(INPUT_BUTTON_LEFT_TRIGGER); idle(8);
    frame(INPUT_BUTTON_UP);
    frame(INPUT_BUTTON_RIGHT);
    g_log = true;
    printf("screen|credits\n"); frame(INPUT_BUTTON_SQUARE);
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "log"))
    {
        print_screens();
        return 0;
    }

    collab_init();
    CHECK(g_loads == 0 && live_sheets() == 0);                  // the default deck costs nothing
    CHECK(!collab_draw_face(CARD_SUIT_SPADES, CARD_RANK_KING, 0, 0, 48, 65, COLOR_WHITE, 0));

    collab_picker_open();
    frame(0);
    CHECK(live_sheets() == 1);                                  // one sheet per frame
    idle(8);
    CHECK(live_sheets() == COLLAB_PER_SUIT);

    frame(INPUT_BUTTON_RIGHT);
    CHECK(!strcmp(selected(CARD_SUIT_SPADES), "default"));      // moving only previews
    frame(INPUT_BUTTON_CROSS);
    CHECK(!strcmp(selected(CARD_SUIT_SPADES), "collab_TW") && !strcmp(selected(CARD_SUIT_HEARTS), "default"));

    frame(INPUT_BUTTON_TRIANGLE);
    CHECK(!strcmp(selected(CARD_SUIT_HEARTS), "collab_AU") && !strcmp(selected(CARD_SUIT_CLUBS), "collab_VS") &&
          !strcmp(selected(CARD_SUIT_DIAMONDS), "collab_DTD"));
    idle(8);
    CHECK(live_sheets() == 9);                                  // ceiling: 6 on the page + 3 other suits

    int most = 0;
    for (int i = 0; i < 40; i++)                                // flip pages faster than they load
    {
        frame(i % 3 == 0 ? INPUT_BUTTON_RIGHT_TRIGGER : i % 5 == 0 ? INPUT_BUTTON_DOWN : 0);
        most = MAX(most, live_sheets());
    }
    CHECK(most <= 9);

    frame(INPUT_BUTTON_SQUARE);
    CHECK(frame(INPUT_BUTTON_CIRCLE));                          // closes the credits, not the screen
    CHECK(!frame(INPUT_BUTTON_CIRCLE));
    CHECK(live_sheets() == 4);                                  // only what the run needs

    g_collab_quads = 0;
    for (int suit = 0; suit < COLLAB_SUITS; suit++)
        for (int rank = 0; rank < CARD_RANK_COUNT; rank++)
            CHECK(collab_draw_face(suit, rank, 0, 0, 48, 65, COLOR_WHITE, 0) == (collab_face_cell(rank) >= 0));
    CHECK(g_collab_quads == 12);
    CHECK(g_dead_binds == 0 && g_stale_binds == 0 && g_offscreen == 0);

    // Back to default everywhere frees everything.
    collab_picker_open();
    while (collab_selected_option(&g_collab_selection, CARD_SUIT_SPADES) != 0)
    {
        frame(INPUT_BUTTON_LEFT);                               // The Witcher -> Default
        frame(INPUT_BUTTON_TRIANGLE);
    }
    CHECK(!frame(INPUT_BUTTON_CIRCLE) && live_sheets() == 0);

    // A Balatro.exe without collab sheets: nothing can be picked, a saved pick draws the default card and is kept.
    g_archive_has_collabs = false;
    collab_ini_read(&g_collab_selection, "collab_clubs", "collab_VS");
    collab_init();
    CHECK(!collab_draw_face(CARD_SUIT_CLUBS, CARD_RANK_KING, 0, 0, 48, 65, COLOR_WHITE, 0));
    collab_picker_open();
    idle(8);
    frame(INPUT_BUTTON_RIGHT);
    frame(INPUT_BUTTON_CROSS);
    frame(INPUT_BUTTON_TRIANGLE);
    CHECK(!strcmp(selected(CARD_SUIT_SPADES), "default") && !strcmp(selected(CARD_SUIT_CLUBS), "collab_VS"));
    CHECK(!frame(INPUT_BUTTON_CIRCLE) && live_sheets() == 0);

    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
