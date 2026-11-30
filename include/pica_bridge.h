#ifndef ROULLETE_PICA_BRIDGE_H
#define ROULLETE_PICA_BRIDGE_H

#include "draw.h"
#include "game.h"

/* Batches use separate tightly packed linear arrays for picaGL's vertex loaders. */
#define PICA_VERTICES_PER_DRAW 2304

bool pica_bridge_init(void);
void pica_bridge_exit(void);
void pica_bridge_begin(const C3D_Mtx *view_projection);
void pica_bridge_draw(const Vec3 *positions, const Color *colors, unsigned count);
void pica_bridge_end(shaderProgram_s *citro_shader);

#endif
