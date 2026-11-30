#ifndef ROULLETE_DRAW_H
#define ROULLETE_DRAW_H

#include <citro3d.h>
#include <tex3ds.h>

typedef struct { u8 r, g, b, a; } Color;
typedef struct { float x, y, z; Color color; float u, v; } Vertex;
typedef struct {
    C3D_Tex tex;
    Tex3DS_SubTexture area;
    bool loaded;
} Art;

#define RGBA(r, g, b, a) ((Color){r, g, b, a})
#define RGB(r, g, b) RGBA(r, g, b, 255)
#define CLEAR_RGBA(r, g, b) (((u32)(r) << 24) | ((u32)(g) << 16) | ((u32)(b) << 8) | 255u)

bool draw_init(void);
void draw_exit(void);
shaderProgram_s *draw_program(void);
bool art_load(Art *art, const char *path);
void art_free(Art *art);
void draw_state(const C3D_Mtx *matrix, bool depth);
void draw_vertices(const Vertex *vertices, unsigned count, C3D_Tex *texture);

#endif
