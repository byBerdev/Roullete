#ifndef ROULLETE_UI_H
#define ROULLETE_UI_H

#include "game.h"

typedef enum {
    SCREEN_SPLASH, SCREEN_MENU, SCREEN_MATCH, SCREEN_PAUSE, SCREEN_RESULT
} Screen;

typedef enum {
    UI_NONE, UI_PLAY, UI_QUIT, UI_RESUME, UI_RESTART, UI_MENU
} UiCommand;

/* Shared layout for touch input and drawing. */
Action ui_touch_action(unsigned x, unsigned y);
UiCommand ui_touch_command(Screen screen, unsigned x, unsigned y);

bool ui_init(void);
void ui_exit(void);
void ui_begin_frame(void);
void ui_draw_top(Screen screen, const Game *game);
void ui_draw_bottom(Screen screen, const Game *game, unsigned held_actions);

#endif
