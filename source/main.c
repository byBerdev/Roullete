#include <3ds.h>
#include <citro3d.h>

#include <math.h>
#include <stdio.h>

#include "audio.h"
#include "draw.h"
#include "game.h"
#include "pica_bridge.h"
#include "ui.h"
#include "world.h"

#define SCREEN_TRANSFER (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | \
                         GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | \
                         GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

static unsigned buttons_to_actions(u32 buttons)
{
    unsigned actions = 0;
    if (buttons & KEY_A) actions |= ACT_SHOT;
    if (buttons & KEY_B) actions |= ACT_PASS;
    if (buttons & KEY_X) actions |= ACT_THROUGH;
    if (buttons & KEY_Y) actions |= ACT_SPIN;
    if (buttons & KEY_L) actions |= ACT_TACKLE;
    if (buttons & KEY_R) actions |= ACT_RUN;
    return actions;
}

static Vec2 movement(u32 keys)
{
    circlePosition pad;
    hidCircleRead(&pad);
    float x = pad.dx / 145.0f, z = pad.dy / 145.0f;
    float length = sqrtf(x * x + z * z);
    if (length > 0.14f) {
        float strength = fminf(1.0f, (length - 0.14f) / 0.86f);
        return (Vec2){x * strength / length, z * strength / length};
    }
    x = ((keys & KEY_DRIGHT) != 0) - ((keys & KEY_DLEFT) != 0);
    z = ((keys & KEY_DUP) != 0) - ((keys & KEY_DDOWN) != 0);
    return (Vec2){x * (x && z ? 0.70710678f : 1.0f),
                  z * (x && z ? 0.70710678f : 1.0f)};
}

static UiCommand key_command(Screen screen, u32 pressed)
{
    if (screen == SCREEN_SPLASH && (pressed & (KEY_A | KEY_START))) return UI_PLAY;
    if (screen == SCREEN_MENU) {
        if (pressed & (KEY_A | KEY_START)) return UI_PLAY;
        if (pressed & KEY_B) return UI_QUIT;
    }
    if (screen == SCREEN_PAUSE) {
        if (pressed & (KEY_A | KEY_START)) return UI_RESUME;
        if (pressed & KEY_Y) return UI_RESTART;
        if (pressed & KEY_B) return UI_MENU;
    }
    if (screen == SCREEN_RESULT) {
        if (pressed & (KEY_A | KEY_START)) return UI_RESTART;
        if (pressed & KEY_B) return UI_MENU;
    }
    return UI_NONE;
}

static void boot_error(const char *detail)
{
    consoleInit(GFX_BOTTOM, NULL);
    puts("ROULLETE");
    puts(detail);
    puts("\nPress START to quit.");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START)
            break;
        gspWaitForVBlank();
    }
}

int main(void)
{
    gfxInitDefault();
    gfxSet3D(false);
    osSetSpeedupEnable(true);
    if (R_FAILED(romfsInit())) {
        boot_error("Could not open the game files.");
        gfxExit();
        return 1;
    }
    bool gpu = C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C3D_RenderTarget *top = NULL, *bottom = NULL;
    if (gpu) {
        top = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
        bottom = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    }
    bool ready = top && bottom && draw_init() && pica_bridge_init() && ui_init() && world_init();
    if (ready) {
        bool new_3ds = false;
        APT_CheckNew3DS(&new_3ds);
        if (!new_3ds)
            C3D_FrameRate(30.0f);
        C3D_RenderTargetSetOutput(top, GFX_TOP, GFX_LEFT, SCREEN_TRANSFER);
        C3D_RenderTargetSetOutput(bottom, GFX_BOTTOM, GFX_LEFT, SCREEN_TRANSFER);
        audio_init();
    }

    Game game;
    game_reset(&game);
    Screen screen = SCREEN_SPLASH;
    float splash_left = 1.27f, accumulator = 0.0f;
    u64 last = osGetTime();
    unsigned pending = 0;
    while (ready && aptMainLoop()) {
        u64 now = osGetTime();
        float dt = fminf(0.06f, (now - last) * 0.001f);
        last = now;
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        touchPosition touch = {0};
        if (held & KEY_TOUCH)
            hidTouchRead(&touch);
        UiCommand command = key_command(screen, down);
        if ((down & KEY_TOUCH) && command == UI_NONE)
            command = ui_touch_command(screen, touch.px, touch.py);
        unsigned held_actions = 0;

        if (screen == SCREEN_SPLASH) {
            splash_left -= dt;
            if (splash_left <= 0.0f || command == UI_PLAY)
                screen = SCREEN_MENU;
        } else if (screen == SCREEN_MATCH) {
            if (down & KEY_START) {
                screen = SCREEN_PAUSE;
                pending = 0;
                accumulator = 0.0f;
            } else {
                Action touched = held & KEY_TOUCH ? ui_touch_action(touch.px, touch.py) : 0;
                held_actions = buttons_to_actions(held) | touched;
                pending |= buttons_to_actions(down);
                if (down & KEY_TOUCH)
                    pending |= touched;
                Vec2 vector = movement(held);
                accumulator += dt;
                while (accumulator >= GAME_STEP) {
                    Controls input = {vector, pending, (held_actions & ACT_RUN) != 0};
                    game_step(&game, input);
                    pending = 0;
                    accumulator -= GAME_STEP;
                }
                if (game.phase == FULL_TIME)
                    screen = SCREEN_RESULT;
            }
        } else if (command == UI_QUIT) {
            break;
        } else if (command == UI_PLAY || command == UI_RESTART) {
            game_reset(&game);
            world_reset_camera(&game);
            screen = SCREEN_MATCH;
            pending = 0;
            accumulator = 0.0f;
        } else if (command == UI_MENU) {
            screen = SCREEN_MENU;
        } else if (command == UI_RESUME) {
            screen = SCREEN_MATCH;
        }

        audio_crowd(screen == SCREEN_MATCH);
        audio_cues(game.cues);
        game.cues = 0;

        if (C3D_FrameBegin(C3D_FRAME_SYNCDRAW)) {
            u32 top_clear = screen == SCREEN_SPLASH || screen == SCREEN_MENU
                                ? CLEAR_RGBA(5, 6, 27) : CLEAR_RGBA(63, 107, 160);
            C3D_RenderTargetClear(top, C3D_CLEAR_ALL, top_clear, 0);
            C3D_RenderTargetClear(bottom, C3D_CLEAR_ALL, CLEAR_RGBA(13, 17, 38), 0);
            ui_begin_frame();
            C3D_FrameDrawOn(top);
            if (screen == SCREEN_MATCH || screen == SCREEN_PAUSE || screen == SCREEN_RESULT)
                world_draw(&game, screen == SCREEN_MATCH ? dt : 0.0f);
            ui_draw_top(screen, &game);
            C3D_FrameDrawOn(bottom);
            ui_draw_bottom(screen, &game, held_actions);
            C3D_FrameEnd(0);
        }
    }
    audio_exit();
    if (top)
        C3D_RenderTargetDelete(top);
    if (bottom)
        C3D_RenderTargetDelete(bottom);
    world_exit();
    ui_exit();
    pica_bridge_exit();
    draw_exit();
    if (gpu)
        C3D_Fini();
    romfsExit();
    if (!ready)
        boot_error("A game resource could not be loaded.");
    gfxExit();
    return ready ? 0 : 1;
}
