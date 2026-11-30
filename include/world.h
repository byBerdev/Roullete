#ifndef ROULLETE_WORLD_H
#define ROULLETE_WORLD_H

#include "game.h"

#include <stdbool.h>

bool world_init(void);
void world_exit(void);
void world_reset_camera(const Game *game);
void world_draw(const Game *game, float camera_dt);

#endif
