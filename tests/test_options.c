// tests/test_options.c -- the Options screen, stake stickers and Reduced Motion, on the real menu.c, draw.c and
// draw_ui.c with a renderer that records what it is asked to draw. Lua lines are 1.0.1o's.

#include "tests.h"

// these five are also defined in host_stubs.c for the other suites
#define input_was_button_pressed    options_button_pressed
#define menu_open_pause             options_open_pause
#define game_draw_loading_text      options_loading_text
#define game_draw_offscreen_deck_info options_offscreen_deck_info
#define g_freeze_cards              options_freeze_cards

#define GU_NEAREST 0
#define GU_LINEAR 1
enum { GU_ALPHA_TEST, GU_COLOR_LOGIC_OP, GU_COPY_INVERTED, GU_GREATER };
#define sceGuEnable(a)
#define sceGuDisable(a)
#define sceGuLogicalOp(a)
#define sceGuAlphaFunc(a, b, c)
#define scePowerSetClockFrequency(a, b, c)
#define sceKernelGetSystemTimeLow() 1u
#define sceKernelDcacheWritebackInvalidateAll()

#include "../src/draw_ui.c"
#include "../src/draw.c"
#include "../src/menu.c"

bool game_init_load_file_values(void);

// ---------- recording renderer, pad and volumes ----------

#define STICKER_TEX 77
#define SWIRL_TEX   88

struct Quad { int tex, u, v; float x, y, w, angle; };
struct Text { char text[64]; float y; };
static struct Quad g_quads[4096];
static struct Text g_texts[256];
static int g_quad_count, g_text_count, g_bound;
static unsigned g_pressed;
static int g_music = 5, g_sfx = 5;

static void clear_log(void) { g_quad_count = g_text_count = 0; }

bool options_button_pressed(unsigned int button) { return (g_pressed & button) != 0; }
bool input_is_button_down(unsigned int button) { (void)button; return false; }

void graphics_set_texture(int texture, int filter) { (void)filter; g_bound = texture; }
void graphics_draw_rotated_quad(float x, float y, float w, float h, int16_t u, int16_t v, int16_t uw, int16_t vh, uint32_t color, float angle)
{
    if (g_quad_count < 4096) g_quads[g_quad_count++] = (struct Quad){ g_bound, u, v, x, y, w, angle };
}
void graphics_draw_quad(float x, float y, float w, float h, int16_t u, int16_t v, int16_t uw, int16_t vh, uint32_t color)
{
    graphics_draw_rotated_quad(x, y, w, h, u, v, uw, vh, color, 0.0f);
}
void graphics_draw_text(int font, const char *text, float x, float y, float size, uint32_t color)
{
    if (g_text_count == 256) return;
    snprintf(g_texts[g_text_count].text, sizeof(g_texts[0].text), "%s", text);
    g_texts[g_text_count++].y = y;
}
void graphics_draw_text_center(int font, const char *text, float x, float y, float size, uint32_t color) { graphics_draw_text(font, text, x, y, size, color); }
void graphics_draw_text_formatted_center(int font, const char *text, void *item, float x, float y, float size, uint32_t color) { graphics_draw_text(font, text, x, y, size, color); }
void graphics_draw_solid_quad(float x, float y, float w, float h, uint32_t color) {}
float graphics_get_text_width(int font, const char *text) { return 6.0f * strlen(text); }
float graphics_get_formatted_text_width(int font, const char *text, void *item) { return 6.0f * strlen(text); }
void graphics_begin_draw() {}
void graphics_end_draw() {}
void graphics_clear(uint32_t color) {}
void graphics_flush_quads() {}
void graphics_set_no_texture() {}
void graphics_set_offscreen_render_target() {}
void graphics_unset_offscreen_render_target() {}
void graphics_clear_loading_text(uint32_t color) {}
void graphics_show_loading_text(int font, const char *text, float x, float y, float size, uint32_t color, bool clear, uint32_t clear_color) {}
void graphics_destroy_image(struct Image *image) {}
struct Image graphics_load_image_from_archive(const char *name) { return (struct Image){ 0 }; }
int graphics_load_texture_from_image_16bit(struct Image *image, int x, int y) { return 0; }
int graphics_load_texture_from_archive_16bit(const char *name, int x, int y) { return 0; }
int graphics_load_texture_16bit(const char *name, int x, int y) { return 0; }
int graphics_load_ttf_font_from_archive(const char *name, float height, bool shadow) { return 0; }
int graphics_load_scaled_font(int font, int scale) { return 0; }
int graphics_load_big_font() { return 0; }
int graphics_load_small_font() { return 0; }

int audio_get_music_volume() { return g_music; }
int audio_get_sfx_volume() { return g_sfx; }
void audio_set_music_volume(int volume) { g_music = volume; }
void audio_set_sfx_volume(int volume) { g_sfx = volume; }
bool audio_save_volumes() { return true; }

void collab_init(void) {}
bool collab_draw_face(int suit, int rank, float x, float y, float w, float h, uint32_t tint, float angle) { return false; }
void collab_picker_open(void) {}
bool collab_picker_update(void) { return false; }
void collab_picker_draw(void) {}

// ---------- helpers ----------

static void press_menu(unsigned button)
{
    g_pressed = button;
    menu_update();
    g_pressed = 0;
}

static void write_ini(const char *text)
{
    FILE *f = fopen(SETTINGS_FILE, "w");
    if (f == NULL) return;
    fputs(text, f);
    fclose(f);
}

static bool ini_has(const char *line)
{
    char text[SETTINGS_BUFFER];
    FILE *f = fopen(SETTINGS_FILE, "r");
    if (f == NULL) return false;
    text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
    fclose(f);
    return strstr(text, line) != NULL;
}

static const struct Quad *find_quad(int tex)
{
    for (int i = 0; i < g_quad_count; i++) if (g_quads[i].tex == tex) return &g_quads[i];
    return NULL;
}

static bool has_text(const char *text)
{
    for (int i = 0; i < g_text_count; i++) if (strstr(g_texts[i].text, text) != NULL) return true;
    return false;
}

static struct Joker make_joker(int type)
{
    struct Joker j;
    memset(&j, 0, sizeof(j));
    j.type = type;
    j.draw.x = 100.0f;
    j.draw.y = 50.0f;
    j.draw.scale = 1.0f;
    return j;
}

// ---------- settings.ini ----------

static void t_parse(void)
{
    static const struct { const char *ini; bool stickers, motion; } rows[] = {
        { "speed = 2\n", false, false },                                    // globals.lua:159 and an unset key: both off
        { "run_stake_stickers = true\nreduced_motion = true\n", true, true },
        { "run_stake_stickers = 1\nreduced_motion = 0\n", true, false },
        { "run_stake_stickers = false\nreduced_motion = 1\n", false, true },
        { "run_stake_stickers = maybe\nreduced_motion = maybe\n", false, false },
    };
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
    {
        TEST_CASE();
        memset(&g_settings, 0, sizeof(g_settings));
        write_ini(rows[i].ini);
        TEST_ASSERT(game_init_load_file_values());
        TEST_ASSERT_EQ_INT(g_settings.run_stake_stickers, rows[i].stickers);
        TEST_ASSERT_EQ_INT(g_settings.reduced_motion, rows[i].motion);
    }
}

// Toggle both rows with the pad, leave, and read the file back with the game's loader.
static void t_screen_persists(void)
{
    TEST_CASE();
    memset(&g_settings, 0, sizeof(g_settings));
    write_ini("hands = 4\nspeed = 2\nreduced_motion = false\n");
    TEST_ASSERT(game_init_load_file_values());
    for (int on = 1; on >= 0; on--)
    {
        menu_open_options(MENU_TITLE);
        for (int i = 0; i < OPTION_STAKE_STICKERS; i++) press_menu(INPUT_BUTTON_DOWN);
        press_menu(INPUT_BUTTON_CROSS);
        press_menu(INPUT_BUTTON_DOWN);
        press_menu(INPUT_BUTTON_RIGHT);
        TEST_ASSERT_EQ_INT(g_settings.run_stake_stickers, on);
        TEST_ASSERT_EQ_INT(g_settings.reduced_motion, on);
        press_menu(INPUT_BUTTON_CIRCLE);
        TEST_ASSERT(ini_has(on ? "run_stake_stickers = true" : "run_stake_stickers = false"));
        TEST_ASSERT(ini_has(on ? "reduced_motion = true" : "reduced_motion = false"));
        TEST_ASSERT(ini_has("hands = 4"));

        g_settings.run_stake_stickers = g_settings.reduced_motion = !on;
        TEST_ASSERT(game_init_load_file_values());
        TEST_ASSERT_EQ_INT(g_settings.run_stake_stickers, on);
        TEST_ASSERT_EQ_INT(g_settings.reduced_motion, on);
    }
}

static void t_screen_layout(void)
{
    TEST_CASE();
    menu_open_options(MENU_TITLE);
    clear_log();
    menu_draw_options();
    float last = 0.0f;
    for (int row = 0; row < OPTION_COUNT; row++)
    {
        const struct Text *label = NULL;       // the first match: the prompt bar has a "Back" too
        for (int i = 0; i < g_text_count && label == NULL; i++) if (!strcmp(g_texts[i].text, g_option_labels[row])) label = &g_texts[i];
        TEST_ASSERT(label != NULL);
        if (label == NULL) continue;
        TEST_ASSERT(label->y >= last + 12.0f && label->y < CAPTION_Y - 12.0f);     // in order, no overlap, above the caption
        last = label->y;
    }
}

// ---------- stake stickers ----------

static void t_sticker_cells(void)
{
    // game.lua:179 G.shared_stickers, in the order of G.sticker_map (game.lua:195)
    static const struct { int x, y; const char *stake; } cells[STAKE_COUNT] = {
        { 1, 0, "White Stake" }, { 2, 0, "Red Stake" }, { 3, 0, "Green Stake" }, { 0, 1, "Black Stake" },
        { 4, 0, "Blue Stake" }, { 1, 1, "Purple Stake" }, { 2, 1, "Orange Stake" }, { 3, 1, "Gold Stake" }
    };
    struct Profile *profile = game_get_profile();
    struct Joker joker = make_joker(JOKER_TYPE_CANIO);
    for (int stake = 0; stake < STAKE_COUNT; stake++)
    {
        TEST_CASE();
        g_settings.run_stake_stickers = true;
        profile->joker_stake_won[JOKER_TYPE_CANIO] = stake + 1;
        clear_log();
        game_draw_joker(&joker);
        const struct Quad *q = find_quad(STICKER_TEX);
        TEST_ASSERT(q != NULL);
        if (q != NULL)
        {
            TEST_ASSERT_EQ_INT(q->u, 1 + 71 * cells[stake].x);
            TEST_ASSERT_EQ_INT(q->v, 1 + 95 * cells[stake].y);
            TEST_ASSERT(q->x == g_quads[1].x && q->y == g_quads[1].y && q->w == g_quads[1].w);     // over the whole card
        }
        game_draw_joker_hint(&joker);
        TEST_ASSERT(has_text(cells[stake].stake));

        g_settings.run_stake_stickers = false;
        clear_log();
        game_draw_joker(&joker);
        game_draw_joker_hint(&joker);
        TEST_ASSERT(find_quad(STICKER_TEX) == NULL);
        TEST_ASSERT(!has_text(cells[stake].stake));
    }

    TEST_CASE();
    g_settings.run_stake_stickers = true;
    joker.face_down = true;                                 // card.lua:4556: a back only shows .sticker, never .sticker_run
    clear_log();
    game_draw_joker(&joker);
    TEST_ASSERT(find_quad(STICKER_TEX) == NULL);
    joker.face_down = false;
    profile->joker_stake_won[JOKER_TYPE_CANIO] = 0;         // never won with it
    clear_log();
    game_draw_joker(&joker);
    TEST_ASSERT(find_quad(STICKER_TEX) == NULL);
}

// Owned row, shop and Buffoon Pack all draw it.
static void t_sticker_places(void)
{
    static void (*const places[])(void) = { game_draw_top_jokers, game_draw_shop_singles, game_draw_booster_items };
    memset(&g_game_state, 0, sizeof(g_game_state));
    g_game_state.input_focused_zone = INPUT_FOCUSED_ZONE_DECK;
    g_game_state.jokers.joker_count = 1;
    g_game_state.jokers.jokers[0] = make_joker(JOKER_TYPE_CANIO);
    g_game_state.shop.total_items = g_game_state.shop.booster_total_items = 1;
    g_game_state.shop.items[0].available = g_game_state.shop.booster_items[0].available = true;
    g_game_state.shop.items[0].type = g_game_state.shop.booster_items[0].type = ITEM_TYPE_JOKER;
    g_game_state.shop.items[0].info.joker = g_game_state.shop.booster_items[0].info.joker = make_joker(JOKER_TYPE_CANIO);
    game_get_profile()->joker_stake_won[JOKER_TYPE_CANIO] = STAKE_GOLD + 1;
    g_settings.run_stake_stickers = true;
    for (int i = 0; i < 3; i++)
    {
        TEST_CASE();
        clear_log();
        places[i]();
        TEST_ASSERT(find_quad(STICKER_TEX) != NULL);
    }
    game_get_profile()->joker_stake_won[JOKER_TYPE_CANIO] = 0;
}

// ---------- Reduced Motion ----------

static float logo_y(int time)
{
    g_menu.time = time;
    g_menu.screen = MENU_TITLE;
    g_menu.logo_texture = 99;
    clear_log();
    menu_draw_title();
    const struct Quad *q = find_quad(99);
    return q != NULL ? q->y : -1.0f;
}

static struct Quad swirl(int time)
{
    clear_log();
    draw_ui_background(0, 0, 0, 1.0f, time);
    return g_quads[0];
}

static void t_reduced_motion(void)
{
    struct DrawObject d = make_joker(JOKER_TYPE_JOKER).draw;
    float x, y;
    for (int reduced = 0; reduced < 2; reduced++)
    {
        g_settings.reduced_motion = reduced;

        TEST_CASE();                                        // cardarea.lua:439-540: idle sway
        g_settings.move_cards = true;
        g_time = 63;
        game_draw_get_oscillating_position(&d, &x, &y);
        TEST_ASSERT_EQ_INT(x == d.x && y == d.y, reduced);

        TEST_CASE();                                        // moveable.lua:251: juice_up, as the port's shake and pop
        event_init();
        d.angle = 0.0f;
        event_add_shake_item(&d, 20);
        event_add_pop_item(&d, 20);
        bool turned = false, scaled = false;
        int frames = 0;
        while (event_run(), ++frames < 10)
        {
            turned |= d.angle != 0.0f;
            scaled |= d.scale != 1.0f;
        }
        TEST_ASSERT_EQ_INT(turned, !reduced);
        TEST_ASSERT_EQ_INT(scaled, !reduced);
        event_init();
        d.angle = 0.0f;
        d.scale = 1.0f;

        TEST_CASE();                                        // game.lua:2465, blind.lua:215: background clock and spin
        struct Quad a = swirl(100), b = swirl(700);
        TEST_ASSERT_EQ_INT(a.angle == b.angle && a.w == b.w, reduced);

        TEST_CASE();                                        // common_events.lua:1139, cardarea.lua:524: the title's float
        TEST_ASSERT_EQ_INT(logo_y(10) == logo_y(50), reduced);
    }
}

int test_options(void)
{
    g_test_failures = 0;
    struct Settings settings = g_settings;
    struct Profile profile = *game_get_profile();
    tex_stickers = STICKER_TEX;
    tex_swirl[0][0] = tex_swirl[0][1] = SWIRL_TEX;

    t_parse();
    t_screen_persists();
    t_screen_layout();
    t_sticker_cells();
    t_sticker_places();
    t_reduced_motion();

    remove(SETTINGS_FILE);
    g_settings = settings;
    *game_get_profile() = profile;
    memset(&g_game_state, 0, sizeof(g_game_state));
    event_init();
    return g_test_failures;
}
