#include "ui.h"
#include "draw.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define UI_CAP 15000

typedef struct { float x, y, w, h; } Rect;
typedef struct {
    u16 code;
    u16 x, y, w, h;
    s16 left, top;
    u16 advance;
} FontGlyph;

#include "font_data.inc"

typedef struct {
    Art art;
    const FontGlyph *glyphs;
    unsigned count, width, height;
    float em, baseline;
} Font;

typedef struct {
    Action action;
    Rect rect;
    char key;
    const char *name;
    Color accent;
} SkillButton;

static const SkillButton skills[] = {
    {ACT_SHOT,    {144, 60, 80, 42}, 'A', "Shoot",   {249, 203, 95, 255}},
    {ACT_PASS,    {230, 60, 80, 42}, 'B', "Pass",   {108, 232, 241, 255}},
    {ACT_SPIN,    {144, 108, 80, 42}, 'Y', "Roulette", {191, 151, 255, 255}},
    {ACT_THROUGH, {230, 108, 80, 42}, 'X', "Through",{145, 198, 255, 255}},
    {ACT_TACKLE,  {144, 156, 80, 42}, 'L', "Tackle",{251, 120, 138, 255}},
    {ACT_RUN,     {230, 156, 80, 42}, 'R', "Sprint", {106, 234, 179, 255}},
};
static const Rect menu_play = {18, 80, 284, 52}, menu_quit = {18, 141, 284, 43};
static const Rect pause_resume = {18, 69, 284, 46}, pause_restart = {18, 124, 136, 44};
static const Rect pause_menu = {166, 124, 136, 44};

static const Color white = {240, 245, 254, 255};
static const Color muted = {156, 171, 203, 255};
static const Color ink = {16, 22, 44, 255};
static const Color teal = {106, 236, 245, 255};
static const Color gold = {248, 205, 102, 255};
static const Color rule = {59, 72, 116, 255};

static Art menu_art, splash_art, scoreboard_art;
static Font display_font = {
    .glyphs = display_glyphs, .count = sizeof(display_glyphs) / sizeof(display_glyphs[0]),
    .width = display_width, .height = display_height, .em = 40.0f, .baseline = 35.0f
};
static Font body_font = {
    .glyphs = body_glyphs, .count = sizeof(body_glyphs) / sizeof(body_glyphs[0]),
    .width = body_width, .height = body_height, .em = 20.0f, .baseline = 17.0f
};
static Vertex *vertices;
static unsigned used, start;
static C3D_Tex *bound;

static bool hit(Rect r, unsigned x, unsigned y)
{
    return (float)x >= r.x && (float)x < r.x + r.w && (float)y >= r.y && (float)y < r.y + r.h;
}

Action ui_touch_action(unsigned x, unsigned y)
{
    for (unsigned i = 0; i < sizeof(skills) / sizeof(skills[0]); ++i)
        if (hit(skills[i].rect, x, y))
            return skills[i].action;
    return 0;
}

UiCommand ui_touch_command(Screen screen, unsigned x, unsigned y)
{
    if (screen == SCREEN_SPLASH)
        return UI_PLAY;
    if (screen == SCREEN_MENU || screen == SCREEN_RESULT) {
        if (hit(menu_play, x, y))
            return screen == SCREEN_MENU ? UI_PLAY : UI_RESTART;
        if (hit(menu_quit, x, y))
            return screen == SCREEN_MENU ? UI_QUIT : UI_MENU;
    } else if (screen == SCREEN_PAUSE) {
        if (hit(pause_resume, x, y))
            return UI_RESUME;
        if (hit(pause_restart, x, y))
            return UI_RESTART;
        if (hit(pause_menu, x, y))
            return UI_MENU;
    }
    return UI_NONE;
}

bool ui_init(void)
{
    vertices = linearAlloc(UI_CAP * sizeof(Vertex));
    return vertices &&
           art_load(&menu_art, "romfs:/menu.t3x") && art_load(&splash_art, "romfs:/splash.t3x") &&
           art_load(&scoreboard_art, "romfs:/score.t3x") &&
           art_load(&display_font.art, "romfs:/display.t3x") &&
           art_load(&body_font.art, "romfs:/body.t3x");
}

void ui_exit(void)
{
    art_free(&body_font.art);
    art_free(&display_font.art);
    art_free(&scoreboard_art);
    art_free(&splash_art);
    art_free(&menu_art);
    if (vertices)
        linearFree(vertices);
}

void ui_begin_frame(void)
{
    used = start = 0;
    bound = NULL;
}

static void flush(void)
{
    if (used > start)
        draw_vertices(vertices + start, used - start, bound);
    start = used;
}

static void bind_texture(C3D_Tex *tex)
{
    if (bound != tex) {
        flush();
        bound = tex;
    }
}

static void vertex(float x, float y, float u, float v, Color c)
{
    if (used < UI_CAP)
        vertices[used++] = (Vertex){x, y, 0.5f, c, u, v};
}

static void quad(Rect r, Color c0, Color c1, Color c2, Color c3,
                 float u0, float v0, float u1, float v1)
{
    float right = r.x + r.w, bottom = r.y + r.h;
    vertex(r.x, r.y, u0, v0, c0);
    vertex(right, r.y, u1, v0, c1);
    vertex(right, bottom, u1, v1, c2);
    vertex(r.x, r.y, u0, v0, c0);
    vertex(right, bottom, u1, v1, c2);
    vertex(r.x, bottom, u0, v1, c3);
}

static void rect(Rect r, Color c)
{
    bind_texture(NULL);
    quad(r, c, c, c, c, 0, 0, 0, 0);
}

static void gradient(Rect r, Color tl, Color tr, Color br, Color bl)
{
    bind_texture(NULL);
    quad(r, tl, tr, br, bl, 0, 0, 0, 0);
}

static void border(Rect r, Color color)
{
    rect((Rect){r.x, r.y, r.w, 1}, color);
    rect((Rect){r.x, r.y + r.h - 1, r.w, 1}, color);
    rect((Rect){r.x, r.y + 1, 1, r.h - 2}, color);
    rect((Rect){r.x + r.w - 1, r.y + 1, 1, r.h - 2}, color);
}

static void circle(float x, float y, float radius, unsigned edges, Color c)
{
    bind_texture(NULL);
    float px = x + radius, py = y;
    for (unsigned i = 1; i <= edges; ++i) {
        float a = 6.2831853f * (float)i / (float)edges;
        float nx = x + radius * cosf(a), ny = y + radius * sinf(a);
        vertex(x, y, 0, 0, c);
        vertex(px, py, 0, 0, c);
        vertex(nx, ny, 0, 0, c);
        px = nx;
        py = ny;
    }
}

static void image_part(Art *art, Rect r, float left, float top, float right, float bottom, Color tint)
{
    Tex3DS_SubTexture area = art->area;
    float width = area.right - area.left, height = area.bottom - area.top;
    bind_texture(&art->tex);
    quad(r, tint, tint, tint, tint, area.left + width * left, area.top + height * top,
         area.left + width * right, area.top + height * bottom);
}

static void image(Art *art, Rect r, Color tint)
{
    image_part(art, r, 0.0f, 0.0f, 1.0f, 1.0f, tint);
}

static unsigned next_char(const char **str)
{
    unsigned a = (unsigned char)*(*str)++;
    if ((a & 0xE0) == 0xC0 && **str)
        return ((a & 31) << 6) | ((unsigned char)*(*str)++ & 63);
    return a;
}

static const FontGlyph *glyph(const Font *f, unsigned code)
{
    if (code >= 32 && code <= 126)
        return f->glyphs + code - 32;
    for (unsigned i = 95; i < f->count; ++i)
        if (f->glyphs[i].code == code)
            return &f->glyphs[i];
    return f->glyphs + '?' - 32;
}

static float text_width(const Font *f, float size, const char *message)
{
    float width = 0.0f;
    while (*message)
        width += glyph(f, next_char(&message))->advance;
    return width * size / f->em;
}

static void text(Font *f, float x, float y, float size, Color color, const char *message)
{
    float scale = size / f->em;
    float baseline = y + f->baseline * scale;
    while (*message) {
        const FontGlyph *g = glyph(f, next_char(&message));
        if (g->w && g->h) {
            Rect r = {x + g->left * scale, baseline + g->top * scale, g->w * scale, g->h * scale};
            image_part(&f->art, r, (float)g->x / f->width, (float)g->y / f->height,
                       (float)(g->x + g->w) / f->width, (float)(g->y + g->h) / f->height, color);
        }
        x += g->advance * scale;
    }
}

static void center(Font *f, float x, float y, float size, Color c, const char *message)
{
    text(f, x - text_width(f, size, message) * 0.5f, y, size, c, message);
}

static void new_screen(float width)
{
    C3D_Mtx ortho;
    Mtx_OrthoTilt(&ortho, 0, width, 240, 0, 0, 1, true);
    draw_state(&ortho, false);
}

static void draw_top_menu(void)
{
    image(&menu_art, (Rect){0, 0, 400, 240}, RGB(208, 211, 229));
    gradient((Rect){0, 0, 400, 240}, RGBA(7, 11, 30, 252), RGBA(9, 10, 30, 23),
             RGBA(10, 13, 42, 80), RGBA(8, 10, 27, 250));
    gradient((Rect){0, 194, 400, 46}, RGBA(10, 14, 37, 0), RGBA(10, 14, 37, 0),
             RGBA(10, 14, 37, 230), RGBA(10, 14, 37, 215));
    rect((Rect){24, 64, 44, 3}, teal);
    text(&body_font, 24, 43, 11, teal, "11v11 FOOTBALL");
    text(&display_font, 22, 70, 67, white, "ROULLETE");
    text(&display_font, 25, 136, 32, gold, "2027");
    text(&body_font, 25, 200, 11, white, "NINTENDO 3DS");
    rect((Rect){0, 237, 400, 3}, RGB(47, 56, 118));
    rect((Rect){0, 237, 129, 3}, teal);
}

static void scoreboard(const Game *g)
{
    image(&scoreboard_art, (Rect){11, 9, 158, 35}, white);
    rect((Rect){13, 43, 154, 2}, RGBA(15, 19, 43, 197));
    text(&body_font, 29, 17, 11, white, "BLU");
    text(&body_font, 128, 17, 11, white, "RED");
    char score[10];
    snprintf(score, sizeof(score), "%d", g->score[0]);
    center(&display_font, 77, 12, 23, white, score);
    snprintf(score, sizeof(score), "%d", g->score[1]);
    center(&display_font, 106, 12, 23, white, score);
    int remaining = (int)ceilf(g->remaining);
    char time[] = "00:00";
    time[0] += (remaining / 60) / 10;
    time[1] += (remaining / 60) % 10;
    time[3] += (remaining % 60) / 10;
    time[4] += remaining % 10;
    rect((Rect){174, 13, 51, 26}, RGBA(10, 16, 36, 229));
    border((Rect){174, 13, 51, 26}, RGBA(145, 176, 205, 116));
    center(&display_font, 199.5f, 15, 21, g->remaining < 16.0f ? gold : white, time);
}

static const char *phase_title(const Game *g)
{
    switch (g->phase) {
        case KICKOFF: return "KICKOFF";
        case GOAL_CELEBRATION: return g->scoring_team == 0 ? "BLUE SCORES!" : "RED SCORES!";
        case SIDELINE: return "THROW-IN";
        case CORNER: return "CORNER KICK";
        case GOAL_KICK: return "GOAL KICK";
        default: return NULL;
    }
}

static void match_banner(const char *message, Color highlight, bool large)
{
    float width = text_width(&display_font, large ? 38 : 22, message) + (large ? 40 : 22);
    float x = 200 - width * 0.5f, y = large ? 93.0f : 191.0f;
    float h = large ? 55.0f : 33.0f;
    rect((Rect){x, y, width, h}, RGBA(13, 17, 41, large ? 237 : 207));
    rect((Rect){x, y + h - 3, width, 3}, highlight);
    center(&display_font, 200, y + (large ? 4 : 1), large ? 38 : 22, white, message);
}

static const char *action_name(Action action)
{
    switch (action) {
        case ACT_SHOT: return "SHOT";
        case ACT_PASS: return "PASS";
        case ACT_THROUGH: return "THROUGH BALL";
        case ACT_SPIN: return "ROULETTE";
        case ACT_TACKLE: return "TACKLE";
        default: return "";
    }
}

void ui_draw_top(Screen screen, const Game *g)
{
    new_screen(400);
    if (screen == SCREEN_SPLASH) {
        image(&splash_art, (Rect){0, 7.5f, 400, 225}, white);
    } else if (screen == SCREEN_MENU) {
        draw_top_menu();
    } else {
        if (screen == SCREEN_PAUSE || screen == SCREEN_RESULT) {
            rect((Rect){0, 0, 400, 240}, RGBA(9, 13, 34, 172));
            const char *headline = screen == SCREEN_PAUSE ? "PAUSED" :
                g->score[0] > g->score[1] ? "BLUE WINS" :
                g->score[1] > g->score[0] ? "RED WINS" : "DRAW";
            center(&display_font, 200, 81, 46, white, headline);
            rect((Rect){176, 141, 48, 3}, teal);
            if (screen == SCREEN_RESULT)
                center(&body_font, 200, 154, 13, muted, "FULL TIME");
        } else {
            const char *phase = phase_title(g);
            if (phase)
                match_banner(phase, g->phase == GOAL_CELEBRATION ? gold : teal, g->phase == GOAL_CELEBRATION);
            else if (g->last_action_time > 0.0f) {
                const Player *p = &g->players[ZIDANE];
                const char *name = p->motion == MOTION_SCISSOR ? "SCISSOR KICK" : action_name(g->last_action);
                match_banner(name, teal, false);
            }
        }
        scoreboard(g);
    }
    flush();
    bound = NULL;
}

static void menu_button(Rect r, char key, const char *name, bool primary)
{
    Color panel_a = primary ? RGB(48, 74, 165) : RGB(32, 38, 70);
    Color panel_b = primary ? RGB(37, 50, 117) : RGB(24, 27, 54);
    gradient(r, panel_a, panel_b, panel_b, panel_a);
    border(r, primary ? RGB(109, 160, 241) : rule);
    if (primary)
        rect((Rect){r.x, r.y, 4, r.h}, teal);
    float middle = r.y + r.h * 0.5f;
    circle(r.x + 23, middle, 10.0f, 16, primary ? teal : rule);
    char letter[] = {key, '\0'};
    center(&body_font, r.x + 23, middle - 6.0f, 12, primary ? ink : white, letter);
    float size = r.w < 150.0f ? 22.0f : 25.0f;
    text(&display_font, r.x + 42, middle - size * 0.56f, size, white, name);
}

static void panel_background(void)
{
    gradient((Rect){0, 0, 320, 240}, RGB(26, 35, 72), RGB(17, 23, 49),
             RGB(8, 13, 34), RGB(13, 18, 44));
    rect((Rect){0, 0, 320, 3}, RGB(60, 68, 140));
    rect((Rect){0, 0, 105, 3}, teal);
}

static void draw_radar(const Game *g)
{
    Rect box = {10, 59, 123, 140};
    rect(box, RGB(14, 41, 49));
    border(box, RGB(53, 87, 104));
    Rect field = {23, 68, 97, 122};
    gradient(field, RGB(27, 77, 64), RGB(25, 74, 58), RGB(18, 57, 54), RGB(24, 73, 62));
    const Color markings = {126, 189, 163, 255};
    border(field, markings);
    rect((Rect){field.x, 128.5f, field.w, 1}, markings);
    circle(71.5f, 129, 11, 20, markings);
    circle(71.5f, 129, 10, 20, RGB(25, 72, 60));
    rect((Rect){field.x + 36.5f, field.y, 24, 13}, RGBA(18, 49, 43, 54));
    border((Rect){field.x + 36.5f, field.y, 24, 13}, markings);
    border((Rect){field.x + 36.5f, field.y + field.h - 13, 24, 13}, markings);
    for (int i = 0; i < PLAYER_COUNT; ++i) {
        Vec2 p = g->players[i].pos;
        float x = field.x + field.w * (p.x / (2 * FIELD_X) + 0.5f);
        float y = field.y + field.h * (0.5f - p.z / (2 * FIELD_Z));
        Color fill = team_of(i) ? RGB(255, 112, 126) : RGB(111, 177, 255);
        if (i == ZIDANE)
            circle(x, y, 4.5f, 12, teal);
        circle(x, y, i == ZIDANE ? 2.8f : 2.2f, 10, fill);
    }
    float x = field.x + field.w * (g->ball.pos.x / (2 * FIELD_X) + 0.5f);
    float y = field.y + field.h * (0.5f - g->ball.pos.z / (2 * FIELD_Z));
    circle(x, y, 3.5f, 12, RGB(14, 25, 49));
    circle(x, y, 2.2f, 12, gold);
}

static void draw_controls(const Game *g, unsigned held)
{
    Color possession = g->ball.owner == ZIDANE ? gold : g->ball.owner >= TEAM_SIZE ? RGB(255, 128, 144) : teal;
    const char *status = g->ball.owner == ZIDANE ? "ZIDANE ON THE BALL" :
        g->ball.owner < 0 ? "LOOSE BALL" : g->ball.owner >= TEAM_SIZE ? "RED POSSESSION" : "BLUE POSSESSION";
    rect((Rect){10, 12, 300, 22}, RGBA(13, 18, 44, 241));
    rect((Rect){10, 12, 3, 22}, possession);
    text(&body_font, 19, 15, 12, possession, status);
    text(&body_font, 10, 42, 10, muted, "PITCH MAP");
    text(&body_font, 145, 42, 10, muted, "CONTROLS");
    draw_radar(g);
    for (unsigned i = 0; i < sizeof(skills) / sizeof(skills[0]); ++i) {
        const SkillButton *b = &skills[i];
        bool active = (held & b->action) || (g->last_action_time > 0.68f && g->last_action == b->action);
        Rect r = b->rect;
        gradient(r, active ? RGB(52, 61, 110) : RGB(35, 43, 83),
                 RGB(28, 33, 68), RGB(20, 26, 56), RGB(26, 34, 76));
        border(r, active ? b->accent : rule);
        circle(r.x + 15, r.y + 21, 9.5f, 16, b->accent);
        char key[] = {b->key, '\0'};
        center(&body_font, r.x + 15, r.y + 15.5f, 12, ink, key);
        float width = text_width(&body_font, 11.0f, b->name);
        float size = fminf(11.0f, 11.0f * (r.w - 32.0f) / width);
        text(&body_font, r.x + 28, r.y + 21.0f - size * 0.59f, size, white, b->name);
    }
    rect((Rect){10, 207, 300, 1}, rule);
    text(&body_font, 10, 217, 11, muted, "CIRCLE PAD");
    text(&body_font, 90, 217, 11, white, "Move");
    text(&body_font, 221, 217, 11, muted, "START");
    text(&body_font, 265, 217, 11, white, "Pause");
}

void ui_draw_bottom(Screen screen, const Game *g, unsigned held)
{
    new_screen(320);
    panel_background();
    switch (screen) {
        case SCREEN_SPLASH:
            center(&body_font, 160, 109, 12, muted, "PRESS A OR TAP TO CONTINUE");
            break;
        case SCREEN_MENU:
            text(&display_font, 18, 22, 37, white, "MATCH");
            menu_button(menu_play, 'A', "PLAY", true);
            menu_button(menu_quit, 'B', "QUIT", false);
            text(&body_font, 18, 208, 11, muted, "Use the buttons or tap the screen.");
            break;
        case SCREEN_PAUSE:
            text(&display_font, 18, 18, 30, white, "MATCH PAUSED");
            menu_button(pause_resume, 'A', "RESUME", true);
            menu_button(pause_restart, 'Y', "RESTART", false);
            menu_button(pause_menu, 'B', "MENU", false);
            text(&body_font, 18, 203, 11, muted, "Press START to resume.");
            break;
        case SCREEN_RESULT:
            text(&display_font, 18, 22, 34, white, "FULL TIME");
            menu_button(menu_play, 'A', "PLAY AGAIN", true);
            menu_button(menu_quit, 'B', "MENU", false);
            break;
        case SCREEN_MATCH:
            draw_controls(g, held);
            break;
    }
    flush();
    bound = NULL;
}
