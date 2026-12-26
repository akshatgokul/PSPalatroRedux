#include "../global.h"
#include "../draw_ui.h"
#include "collab_ui.h"

extern int tex_enhancers, tex_deck, tex_deck2;  // draw.c

// stb_image is compiled in graphics.c. graphics_load_image_from_archive is not used here because
// it paints the boot log and progress bar over the screen.
extern unsigned char *stbi_load_from_memory(const unsigned char *buffer, int len, int *x, int *y, int *channels, int desired_channels);
extern void stbi_image_free(void *data);

#define SPRITE_W    69
#define SPRITE_H    93
#define CELL_W      71
#define CELL_H      95
#define BLANK_U     71      // plain white card in Enhancers.png
#define BLANK_V     1

// ---- sheets -----------------------------------------------------------------

enum SheetState { SHEET_UNLOADED, SHEET_MISSING, SHEET_READY };

static struct { enum SheetState state; int texture; } g_sheets[COLLAB_COUNT];
static bool g_sheet_contrast;   // latched at boot like the deck sheet, so J/Q/K always match the rest

static void sheet_load(int collab)
{
    char path[64];
    size_t size;
    g_sheets[collab].state = SHEET_MISSING;
    if (!collab_texture_path(collab, g_sheet_contrast, path, sizeof(path))) return;
    uint8_t *file = archive_load_file_entry(path, &size);
    if (file == NULL) return;   // Balatro.exe older than the collabs

    struct Image image;
    image.data = stbi_load_from_memory(file, (int)size, &image.w, &image.h, &image.channels, 4);
    free(file);
    if (image.data == NULL) return;
    if (image.w == COLLAB_SHEET_W && image.h == COLLAB_SHEET_H)
    {
        g_sheets[collab].texture = graphics_load_texture_from_image_16bit(&image, 0, 0);
        if (g_sheets[collab].texture >= 0) g_sheets[collab].state = SHEET_READY;
    }
    stbi_image_free(image.data);
}

static void sheet_unload(int collab)
{
    graphics_destroy_texture(g_sheets[collab].texture);
    g_sheets[collab].state = SHEET_UNLOADED;
}

// Frees every sheet that is no longer needed, then loads at most `max_loads` missing ones.
// Runs between frames only: the GE has finished with the textures by then (graphics_end_draw syncs).
// graphics_set_texture skips a bind when the slot number repeats, so a sheet must not be the last
// texture of a picker frame (the prompt bar is): the next sheet loaded may reuse its slot.
static void sheets_sync(int page_suit, int max_loads)
{
    uint32_t wanted = collab_wanted(&g_collab_selection, page_suit);
    for (int i = 0; i < COLLAB_COUNT; i++)
    {
        if (!(wanted >> i & 1) && g_sheets[i].state == SHEET_READY) sheet_unload(i);
    }
    for (int i = 0; i < COLLAB_COUNT && max_loads > 0; i++)
    {
        if (!(wanted >> i & 1) || g_sheets[i].state != SHEET_UNLOADED) continue;
        sheet_load(i);
        max_loads--;
    }
}

void collab_init(void)
{
    g_sheet_contrast = g_settings.high_contrast;
    sheets_sync(-1, COLLAB_SUITS);
}

static bool draw_collab_front(int collab, int rank, float x, float y, float w, float h, uint32_t tint, float angle)
{
    int cell = collab_face_cell(rank);
    if (collab == COLLAB_NONE || cell < 0 || g_sheets[collab].state != SHEET_READY) return false;
    graphics_set_texture(g_sheets[collab].texture, GRAPHICS_TEXTURE_FILTER_LINEAR);
    graphics_draw_rotated_quad(x, y, w, h, 1 + cell * CELL_W, 1, SPRITE_W, SPRITE_H, tint, angle);
    return true;
}

bool collab_draw_face(int suit, int rank, float x, float y, float w, float h, uint32_t tint, float angle)
{
    if (collab_face_cell(rank) < 0) return false;
    return draw_collab_front(collab_at(suit, collab_selected_option(&g_collab_selection, suit)), rank, x, y, w, h, tint, angle);
}

// ---- picker -----------------------------------------------------------------

static struct
{
    int page;           // index into g_collab_suits
    int option;         // highlighted cell
    bool credits;
} g_picker;

static const char *const g_suit_names[COLLAB_SUITS] = { "Hearts", "Clubs", "Diamonds", "Spades" };
// G.C.SO_2 (globals.lua): the four suit colours that stay apart on a dark panel
static const uint32_t g_suit_colors[COLLAB_SUITS] = { UI_HEX(0xF83B2F), UI_HEX(0x008EE6), UI_HEX(0xE29000), UI_HEX(0x4F31B9) };

static int picker_suit(void)
{
    return g_collab_suits[g_picker.page];
}

static void picker_set_page(int page)
{
    g_picker.page = page;
    g_picker.option = collab_selected_option(&g_collab_selection, picker_suit());
}

void collab_picker_open(void)
{
    g_picker.credits = false;
    picker_set_page(0);
}

bool collab_picker_update(void)
{
    if (input_was_button_pressed(INPUT_BUTTON_CIRCLE))
    {
        audio_play_sfx(SFX_CANCEL, 1.0f);
        if (g_picker.credits)
        {
            g_picker.credits = false;
            return true;
        }
        sheets_sync(-1, COLLAB_SUITS);
        return false;
    }

    int page_delta = input_was_button_pressed(INPUT_BUTTON_RIGHT_TRIGGER) - input_was_button_pressed(INPUT_BUTTON_LEFT_TRIGGER);
    int dx = input_was_button_pressed(INPUT_BUTTON_RIGHT) - input_was_button_pressed(INPUT_BUTTON_LEFT);
    int dy = input_was_button_pressed(INPUT_BUTTON_DOWN) - input_was_button_pressed(INPUT_BUTTON_UP);
    if (page_delta != 0)
    {
        audio_play_sfx(SFX_HIGHLIGHT2, 1.0f);
        picker_set_page(flow_wrap(g_picker.page, page_delta, COLLAB_SUITS));
    }
    else if (dx != 0 || dy != 0)
    {
        audio_play_sfx(SFX_HIGHLIGHT1, 1.0f);
        g_picker.option = collab_grid_move(g_picker.option, dx, dy);
    }

    if (input_was_button_pressed(INPUT_BUTTON_SQUARE))
    {
        audio_play_sfx(SFX_BUTTON, 1.0f);
        g_picker.credits = !g_picker.credits;
    }

    bool one = input_was_button_pressed(INPUT_BUTTON_CROSS), all = input_was_button_pressed(INPUT_BUTTON_TRIANGLE);
    if (one || all)
    {
        int collab = collab_at(picker_suit(), g_picker.option);
        bool usable = collab == COLLAB_NONE || g_sheets[collab].state != SHEET_MISSING;
        audio_play_sfx(usable ? SFX_CARD_SELECT : SFX_CANCEL, 1.0f);
        if (usable && all) collab_select_all(&g_collab_selection, g_picker.option);
        else if (usable) collab_select(&g_collab_selection, picker_suit(), g_picker.option);
    }

    sheets_sync(picker_suit(), 1);  // one sheet per frame, so turning a page never stalls the D-pad
    return true;
}

static void picker_panel(float x, float y, float w, float h)
{
    draw_ui_rect(x + 2.0f, y + 3.0f, w, h, 5.0f, UI_SHADOW);
    draw_ui_rect(x, y, w, h, 5.0f, UI_L_BLACK);
    draw_ui_rect(x + 2.0f, y + 2.0f, w - 4.0f, h - 4.0f, 4.0f, UI_BLACK);
}

// A card of the page's suit as `collab` would show it; the default deck stands in until its sheet is loaded.
static void picker_card(int collab, int rank, float x, float y, float w, float h, uint32_t tint)
{
    graphics_set_texture(tex_enhancers, GRAPHICS_TEXTURE_FILTER_LINEAR);
    graphics_draw_quad(x, y, w, h, BLANK_U, BLANK_V, SPRITE_W, SPRITE_H, tint);
    if (draw_collab_front(collab, rank, x, y, w, h, tint, 0.0f)) return;
    graphics_set_texture(rank < 7 ? tex_deck : tex_deck2, GRAPHICS_TEXTURE_FILTER_LINEAR);
    graphics_draw_quad(x, y, w, h, 1 + CELL_W * (rank % 7), 1 + CELL_H * picker_suit(), SPRITE_W, SPRITE_H, tint);
}

#define TAB_W       100.0f
#define TAB_PITCH   106.0f
#define TAB_X       31.0f

static void picker_draw_tabs(void)
{
    draw_ui_button_icon(UI_ICON_L, 9.0f, 6.0f, 16.0f);
    draw_ui_button_icon(UI_ICON_R, SCREEN_WIDTH - 25.0f, 6.0f, 16.0f);
    for (int page = 0; page < COLLAB_SUITS; page++)
    {
        int suit = g_collab_suits[page];
        float x = TAB_X + page * TAB_PITCH;
        draw_ui_button(x, 5.0f, TAB_W, 17.0f, page == g_picker.page ? g_suit_colors[suit] : UI_GREY, page == g_picker.page);
        graphics_draw_text_center(font_small, g_suit_names[suit], x + TAB_W / 2.0f, 13.0f, 1.0f, COLOR_WHITE);
        // gold dot: this suit wears a collab
        if (collab_selected_option(&g_collab_selection, suit) != 0) draw_ui_rect(x + 7.0f, 10.0f, 7.0f, 7.0f, 3.5f, UI_MONEY);
    }
}

#define PANEL_Y     30.0f
#define PANEL_H     152.0f
#define GRID_X      8.0f
#define GRID_W      258.0f
#define GRID_PITCH_X 62.0f
#define GRID_PITCH_Y 72.0f
#define ICON_W      46.0f
#define ICON_H      62.0f
#define INFO_X      272.0f
#define INFO_W      200.0f

static void picker_draw_grid(int selected)
{
    picker_panel(GRID_X, PANEL_Y, GRID_W, PANEL_H);
    for (int option = 0; option < COLLAB_OPTIONS; option++)
    {
        int collab = collab_at(picker_suit(), option);
        bool dim = collab != COLLAB_NONE && g_sheets[collab].state != SHEET_READY;
        float x = GRID_X + 13.0f + (option % COLLAB_GRID_COLS) * GRID_PITCH_X;
        float y = PANEL_Y + 9.0f + (option / COLLAB_GRID_COLS) * GRID_PITCH_Y;
        if (option == g_picker.option) draw_ui_rect(x - 4.0f, y - 4.0f, ICON_W + 8.0f, ICON_H + 8.0f, 4.0f, COLOR_WHITE);
        if (option == selected) draw_ui_rect(x - 2.0f, y - 2.0f, ICON_W + 4.0f, ICON_H + 4.0f, 3.0f, UI_GREEN);
        picker_card(collab, CARD_RANK_KING, x, y, ICON_W, ICON_H, dim ? 0xFF606060 : COLOR_WHITE);
        if (option == selected)
        {
            draw_ui_box(x, y + ICON_H - 13.0f, ICON_W, 13.0f, UI_GREEN);
            graphics_draw_text_center(font_small, "In use", x + ICON_W / 2.0f, y + ICON_H - 6.0f, 1.0f, COLOR_WHITE);
        }
    }
}

static void picker_draw_info(int collab, int selected)
{
    const struct CollabDef *def = collab == COLLAB_NONE ? NULL : &g_collabs[collab];
    const float cx = INFO_X + INFO_W / 2.0f;
    char line[64];

    picker_panel(INFO_X, PANEL_Y, INFO_W, PANEL_H);
    graphics_draw_text_center(font_small, def ? def->name : "Default", cx, PANEL_Y + 13.0f, 1.0f, COLOR_WHITE);
    for (int i = 0; i < 3; i++)
    {
        picker_card(collab, CARD_RANK_KING - i, INFO_X + 10.0f + i * 62.0f, PANEL_Y + 25.0f, 56.0f, 75.0f, COLOR_WHITE);
    }

    snprintf(line, sizeof(line), def && def->artist ? "Art by %s" : "%s", def && def->artist ? def->artist : def ? "Friends of Jimbo" : "Balatro deck");
    graphics_draw_text_center(font_small, line, cx, PANEL_Y + 112.0f, 1.0f, UI_JOKER_GREY);

    uint32_t color = UI_MONEY;
    if (def && g_sheets[collab].state == SHEET_MISSING)
    {
        snprintf(line, sizeof(line), "Not in your Balatro.exe");
        color = UI_RED;
    }
    else if (g_picker.option == selected)
    {
        snprintf(line, sizeof(line), "In use for %s", g_suit_names[picker_suit()]);
        color = UI_GREEN;
    }
    else snprintf(line, sizeof(line), "Press X to use for %s", g_suit_names[picker_suit()]);
    graphics_draw_text_center(font_small, line, cx, PANEL_Y + 126.0f, 1.0f, color);

    if (def) snprintf(line, sizeof(line), "All Suits: collab %d of each", g_picker.option);
    else snprintf(line, sizeof(line), "All Suits: back to default");
    graphics_draw_text_center(font_small, line, cx, PANEL_Y + 140.0f, 1.0f, UI_JOKER_GREY);
}

static void picker_draw_credits(int collab)
{
    const struct CollabDef *def = collab == COLLAB_NONE ? NULL : &g_collabs[collab];
    const float cx = SCREEN_WIDTH / 2.0f;
    char line[64];

    picker_panel(GRID_X, PANEL_Y, SCREEN_WIDTH - 2.0f * GRID_X, PANEL_H);
    graphics_draw_text_center(font_small, def ? def->name : "Default", cx, PANEL_Y + 15.0f, 1.0f, COLOR_WHITE);
    if (def == NULL) return;
    if (def->artist)
    {
        snprintf(line, sizeof(line), "Art by %s%s%s", def->artist, def->artist_link ? "  -  " : "", def->artist_link ? def->artist_link : "");
        graphics_draw_text_center(font_small, line, cx, PANEL_Y + 33.0f, 1.0f, UI_MONEY);
    }
    for (int i = 0; i < COLLAB_LEGAL_LINES && def->legal[i] != NULL; i++)
    {
        graphics_draw_text_center(font_small, def->legal[i], cx, PANEL_Y + 55.0f + i * 15.0f, 1.0f, UI_JOKER_GREY);
    }
}

// The highlighted option on the whole suit, Ace to 2: how the faces sit next to the pips.
static void picker_draw_strip(int collab)
{
    picker_panel(8.0f, 187.0f, SCREEN_WIDTH - 16.0f, 60.0f);
    for (int i = 0; i < CARD_RANK_COUNT; i++)
    {
        picker_card(collab, CARD_RANK_ACE - i, 14.0f + i * 35.0f, 192.0f, 33.0f, 44.0f, COLOR_WHITE);
        // the ranks a collab changes
        if (collab_face_cell(CARD_RANK_ACE - i) >= 0) draw_ui_rect(14.0f + i * 35.0f, 239.0f, 33.0f, 3.0f, 1.5f, g_suit_colors[picker_suit()]);
    }
}

void collab_picker_draw(void)
{
    static const struct UiPrompt prompts[] = {
        { { UI_ICON_UP, UI_ICON_DOWN, UI_ICON_LEFT, UI_ICON_RIGHT }, "Move" }, { { UI_ICON_CROSS }, "Use" },
        { { UI_ICON_TRIANGLE }, "All Suits" }, { { UI_ICON_SQUARE }, "Credits" }, { { UI_ICON_CIRCLE }, "Back" }
    };
    int collab = collab_at(picker_suit(), g_picker.option);
    int selected = collab_selected_option(&g_collab_selection, picker_suit());

    picker_draw_tabs();
    if (g_picker.credits)
    {
        picker_draw_credits(collab);
    }
    else
    {
        picker_draw_grid(selected);
        picker_draw_info(collab, selected);
    }
    picker_draw_strip(collab);
    draw_ui_prompt_bar(prompts, 5);
}
