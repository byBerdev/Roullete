#include "world.h"
#include "draw.h"
#include "pica_bridge.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846f
#define TAU (2.0f * PI)
#define STATIC_CAP 17500
#define MOTION_CAP 30000
#define EFFECT_CAP 1450
#define TURF_CAP 180

typedef struct {
    Vertex *verts;
    unsigned count, capacity;
    bool overflow;
} Mesh;

typedef struct {
    u8 r, g, b, uniform, shade;
} PlayerColor;

typedef struct {
    unsigned vertex_count, index_count;
    u16 frames[MOTION_COUNT];
    unsigned base[MOTION_COUNT];
    PlayerColor *colors;
    u16 *indices;
    s16 *poses;
    Vec3 *positions;
} Model;

static Vertex *stadium;
static unsigned stadium_count;
static Mesh stadium_details, turf_mesh, effects;
static Art turf_art;
static Model hero, team;
static Vec3 *actor_positions;
static Color *actor_colors;
static unsigned actor_count;
static C3D_Mtx camera_matrix;
static Vec2 focus;

static Vec3 point(float x, float y, float z) { return (Vec3){x, y, z}; }

static void vtx(Mesh *m, Vec3 p, Color c, float u, float v)
{
    if (m->count == m->capacity) {
        m->overflow = true;
        return;
    }
    m->verts[m->count++] = (Vertex){p.x, p.y, p.z, c, u, v};
}

static void tri(Mesh *m, Vec3 a, Vec3 b, Vec3 c, Color color)
{
    vtx(m, a, color, 0, 0);
    vtx(m, b, color, 0, 0);
    vtx(m, c, color, 0, 0);
}

static void quad(Mesh *m, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color color)
{
    tri(m, a, b, c, color);
    tri(m, a, c, d, color);
}

static void flat_rect(Mesh *m, float x0, float z0, float x1, float z1, float y, Color color)
{
    quad(m, point(x0, y, z0), point(x1, y, z0), point(x1, y, z1), point(x0, y, z1), color);
}

static void turf_rect(float x0, float z0, float x1, float z1, float y, Color color)
{
    const Vec3 a = {x0, y, z1}, b = {x1, y, z1}, c = {x1, y, z0}, d = {x0, y, z0};
    float u = fabsf(x1 - x0) / 6.5f, v = fabsf(z1 - z0) / 6.5f;
    vtx(&turf_mesh, a, color, 0, 0);
    vtx(&turf_mesh, b, color, u, 0);
    vtx(&turf_mesh, c, color, u, v);
    vtx(&turf_mesh, a, color, 0, 0);
    vtx(&turf_mesh, c, color, u, v);
    vtx(&turf_mesh, d, color, 0, v);
}

static void stripe(Mesh *m, float x0, float z0, float x1, float z1,
                   float y, float width, Color color)
{
    float dx = x1 - x0, dz = z1 - z0;
    float rad = width * 0.5f / sqrtf(dx * dx + dz * dz);
    float x = dz * rad, z = -dx * rad;
    quad(m, point(x0 + x, y, z0 + z), point(x1 + x, y, z1 + z),
         point(x1 - x, y, z1 - z), point(x0 - x, y, z0 - z), color);
}

static void arc(Mesh *m, float x, float z, float radius, float y, float width,
                float begin, float end, unsigned segments, Color color)
{
    float px = x + radius * cosf(begin), pz = z + radius * sinf(begin);
    for (unsigned i = 1; i <= segments; ++i) {
        float angle = begin + (end - begin) * (float)i / (float)segments;
        float nx = x + radius * cosf(angle), nz = z + radius * sinf(angle);
        stripe(m, px, pz, nx, nz, y, width, color);
        px = nx;
        pz = nz;
    }
}

static void ellipse(Mesh *m, float x, float y, float z, float rx, float rz,
                    unsigned segments, Color color)
{
    Vec3 center = {x, y, z}, prev = {x + rx, y, z};
    for (unsigned i = 1; i <= segments; ++i) {
        float angle = TAU * (float)i / (float)segments;
        Vec3 p = {x + rx * cosf(angle), y, z + rz * sinf(angle)};
        tri(m, center, prev, p, color);
        prev = p;
    }
}

static void box(Mesh *m, Vec3 a, Vec3 b, Color front, Color side)
{
    Vec3 p[8] = {
        {a.x, a.y, a.z}, {b.x, a.y, a.z}, {b.x, b.y, a.z}, {a.x, b.y, a.z},
        {a.x, a.y, b.z}, {b.x, a.y, b.z}, {b.x, b.y, b.z}, {a.x, b.y, b.z}
    };
    quad(m, p[0], p[1], p[2], p[3], front);
    quad(m, p[4], p[5], p[6], p[7], front);
    quad(m, p[0], p[4], p[7], p[3], side);
    quad(m, p[1], p[5], p[6], p[2], side);
    quad(m, p[2], p[3], p[7], p[6], side);
}

static void net_strip(Mesh *m, Vec3 a, Vec3 b, bool across, Color color)
{
    float dx = across ? 0.0f : 0.026f;
    float dy = across ? 0.024f : 0.0f;
    quad(m, a, b, point(b.x + dx, b.y + dy, b.z),
         point(a.x + dx, a.y + dy, a.z), color);
}

static void goal_mesh(Mesh *m, float direction)
{
    float z = direction * FIELD_Z, back = z + direction * 2.35f;
    float low_z = fminf(z, back), high_z = fmaxf(z, back);
    Color pipe = RGB(232, 241, 232), shade = RGB(158, 183, 186);
    for (int sign = -1; sign <= 1; sign += 2) {
        float x = GOAL_X * sign;
        box(m, point(x - 0.055f, 0.0f, z - 0.055f),
            point(x + 0.055f, GOAL_Y + 0.055f, z + 0.055f), pipe, shade);
        box(m, point(x - 0.024f, 0.04f, low_z),
            point(x + 0.024f, 0.091f, high_z), shade, pipe);
        box(m, point(x - 0.032f, GOAL_Y - 0.051f, low_z),
            point(x + 0.032f, GOAL_Y, high_z), pipe, shade);
    }
    box(m, point(-GOAL_X - 0.055f, GOAL_Y - 0.055f, z - 0.055f),
        point(GOAL_X + 0.055f, GOAL_Y + 0.055f, z + 0.055f), pipe, shade);
    Color net = RGB(151, 186, 178);
    for (int i = 0; i <= 20; ++i) {
        float x = -GOAL_X + 2.0f * GOAL_X * (float)i / 20.0f;
        net_strip(m, point(x, 0.08f, back), point(x, GOAL_Y, back), false, net);
        net_strip(m, point(x, GOAL_Y, back), point(x, GOAL_Y, z), false, net);
    }
    for (int i = 0; i <= 7; ++i) {
        float y = 0.10f + (GOAL_Y - 0.10f) * (float)i / 7.0f;
        net_strip(m, point(-GOAL_X, y, back), point(GOAL_X, y, back), true, net);
        net_strip(m, point(-GOAL_X, y, back), point(-GOAL_X, y, z), true, net);
        net_strip(m, point(GOAL_X, y, back), point(GOAL_X, y, z), true, net);
    }
}

static void pitch_mesh(void)
{
    Mesh *m = &stadium_details;
    Color line = RGB(224, 239, 216);
    const float z0 = -FIELD_Z;
    const float y = 0.018f;
    for (int i = 0; i < 12; ++i) {
        float near = z0 + 2.0f * FIELD_Z * (float)i / 12.0f;
        float far = z0 + 2.0f * FIELD_Z * (float)(i + 1) / 12.0f;
        Color green = i % 2 ? RGB(53, 138, 73) : RGB(43, 123, 67);
        turf_rect(-FIELD_X, near, FIELD_X, far, 0.0f, green);
    }
    turf_rect(-38.4f, -56.5f, -FIELD_X, 56.5f, -0.008f, RGB(31, 96, 65));
    turf_rect(FIELD_X, -56.5f, 38.4f, 56.5f, -0.008f, RGB(31, 96, 65));
    turf_rect(-FIELD_X, FIELD_Z, FIELD_X, 56.5f, -0.008f, RGB(31, 96, 65));
    turf_rect(-FIELD_X, -56.5f, FIELD_X, -FIELD_Z, -0.008f, RGB(31, 96, 65));
    flat_rect(m, -105, -135, 105, 135, -0.23f, RGB(27, 52, 60));

    stripe(m, -FIELD_X, 0, FIELD_X, 0, y, 0.15f, line);
    arc(m, 0, 0, 9.15f, y, 0.15f, 0.0f, TAU, 76, line);
    ellipse(m, 0, y, 0, 0.18f, 0.18f, 10, line);
    for (int sign = -1; sign <= 1; sign += 2) {
        float s = (float)sign;
        stripe(m, s * FIELD_X, -FIELD_Z, s * FIELD_X, FIELD_Z, y, 0.15f, line);
        float line_z = s * FIELD_Z;
        stripe(m, -FIELD_X, line_z, FIELD_X, line_z, y, 0.15f, line);
        for (int box_type = 0; box_type < 2; ++box_type) {
            float width = box_type ? 9.16f : 20.16f;
            float depth = box_type ? 5.5f : 16.45f;
            float box_z = s * (FIELD_Z - depth);
            stripe(m, -width, line_z, -width, box_z, y, 0.15f, line);
            stripe(m, width, line_z, width, box_z, y, 0.15f, line);
            stripe(m, -width, box_z, width, box_z, y, 0.15f, line);
        }
        float dot_z = s * (FIELD_Z - 11.0f);
        arc(m, 0, dot_z, 9.15f, y, 0.15f,
            sign > 0 ? 3.79f : 0.64f, sign > 0 ? 5.64f : 2.50f, 28, line);
        ellipse(m, 0, y, dot_z, 0.16f, 0.16f, 10, line);
        goal_mesh(m, s);

        for (int i = 0; i < 18; ++i) {
            float z = (float)(i - 9) * 6.0f;
            float x = s * 35.6f;
            Color board = i % 3 == 0 ? RGB(41, 65, 147) : RGB(58, 42, 104);
            box(m, point(x - 0.11f, 0.02f, z + 0.14f),
                point(x + 0.11f, 0.86f, z + 5.82f), board, RGB(70, 105, 156));
            float inner = x - s * 0.13f;
            quad(m, point(inner, 0.59f, z + 0.56f), point(inner, 0.59f, z + 5.35f),
                 point(inner, 0.67f, z + 5.35f), point(inner, 0.67f, z + 0.56f), RGB(108, 191, 227));
        }
        for (int i = -6; i <= 6; ++i) {
            if (i == 0)
                continue;
            float x = (float)i * 5.5f;
            float z = s * 55.6f;
            Color board = i % 2 ? RGB(156, 38, 69) : RGB(75, 47, 136);
            box(m, point(x - 2.56f, 0.02f, z - 0.15f),
                point(x + 2.56f, 0.91f, z + 0.15f), board, RGB(121, 93, 168));
        }
    }
}

static bool read_exact(FILE *f, void *ptr, size_t bytes)
{
    return fread(ptr, 1, bytes, f) == bytes;
}

static bool load_stadium(void)
{
    FILE *f = fopen("romfs:/stadium.rls", "rb");
    if (!f)
        return false;
    char magic[4];
    u32 count;
    bool ok = read_exact(f, magic, 4) && memcmp(magic, "RLS1", 4) == 0 &&
              read_exact(f, &count, 4) && count > 0 && count <= 64000 && count % 3 == 0;
    if (ok) {
        stadium = linearAlloc(count * sizeof(*stadium));
        ok = stadium != NULL;
    }
    struct { float x, y, z; Color color; } chunk[256];
    for (unsigned offset = 0; ok && offset < count;) {
        unsigned amount = count - offset < 256 ? count - offset : 256;
        ok = read_exact(f, chunk, amount * sizeof(*chunk));
        if (!ok)
            break;
        for (unsigned i = 0; i < amount; ++i) {
            stadium[offset + i] = (Vertex){
                chunk[i].x, chunk[i].y, chunk[i].z, chunk[i].color, 0, 0
            };
        }
        offset += amount;
    }
    if (ok)
        stadium_count = count;
    fclose(f);
    return ok;
}

static bool load_model(Model *m, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    char magic[4];
    u16 header[3];
    bool ok = read_exact(f, magic, 4) && memcmp(magic, "RLM1", 4) == 0 &&
              read_exact(f, header, sizeof(header)) && header[0] > 0 && header[0] <= 3000 &&
              header[1] > 0 && header[1] <= 12000 && header[1] % 3 == 0 &&
              header[2] == MOTION_COUNT && read_exact(f, m->frames, sizeof(m->frames));
    unsigned total = 0;
    for (unsigned i = 0; ok && i < MOTION_COUNT; ++i) {
        ok = m->frames[i] >= 2 && m->frames[i] <= 400;
        m->base[i] = total;
        total += m->frames[i];
    }
    if (ok) {
        m->vertex_count = header[0];
        m->index_count = header[1];
        size_t colors = m->vertex_count * sizeof(*m->colors);
        size_t indices = m->index_count * sizeof(*m->indices);
        size_t poses = total * m->vertex_count * 3 * sizeof(*m->poses);
        m->colors = malloc(colors);
        m->indices = malloc(indices);
        m->poses = malloc(poses);
        m->positions = malloc(m->vertex_count * sizeof(*m->positions));
        ok = m->colors && m->indices && m->poses && m->positions &&
             read_exact(f, m->colors, colors) && read_exact(f, m->indices, indices) &&
             read_exact(f, m->poses, poses);
        for (unsigned i = 0; ok && i < m->index_count; ++i)
            ok = m->indices[i] < m->vertex_count;
    }
    fclose(f);
    return ok;
}

static void free_model(Model *m)
{
    free(m->colors);
    free(m->indices);
    free(m->poses);
    free(m->positions);
}

static Mesh make_mesh(unsigned count)
{
    return (Mesh){.verts = linearAlloc(count * sizeof(Vertex)), .capacity = count};
}

bool world_init(void)
{
    stadium_details = make_mesh(STATIC_CAP);
    effects = make_mesh(EFFECT_CAP);
    turf_mesh = make_mesh(TURF_CAP);
    actor_positions = linearAlloc(MOTION_CAP * sizeof(*actor_positions));
    actor_colors = linearAlloc(MOTION_CAP * sizeof(*actor_colors));
    if (!stadium_details.verts || !turf_mesh.verts || !effects.verts ||
        !actor_positions || !actor_colors ||
        !art_load(&turf_art, "romfs:/turf.t3x") || !load_stadium() ||
        !load_model(&hero, "romfs:/zidane.rlm") || !load_model(&team, "romfs:/team.rlm"))
        return false;
    C3D_TexSetWrap(&turf_art.tex, GPU_REPEAT, GPU_REPEAT);
    pitch_mesh();
    return !stadium_details.overflow && !turf_mesh.overflow &&
           hero.index_count + (PLAYER_COUNT - 1) * team.index_count + 480 <= MOTION_CAP;
}

void world_exit(void)
{
    free_model(&hero);
    free_model(&team);
    art_free(&turf_art);
    if (stadium)
        linearFree(stadium);
    if (stadium_details.verts)
        linearFree(stadium_details.verts);
    if (turf_mesh.verts)
        linearFree(turf_mesh.verts);
    if (effects.verts)
        linearFree(effects.verts);
    if (actor_positions)
        linearFree(actor_positions);
    if (actor_colors)
        linearFree(actor_colors);
}

void world_reset_camera(const Game *game) { focus = game->players[ZIDANE].pos; }

static void camera(const Game *g, float dt)
{
    Vec2 target = g->players[ZIDANE].pos;
    if (g->phase == GOAL_CELEBRATION && g->scoring_team == 0)
        target = (Vec2){g->ball.pos.x, FIELD_Z - 4.5f};
    float z_ahead = 4.7f;
    float blend = 1.0f - expf(-6.5f * dt);
    focus.x += (target.x - focus.x) * blend;
    focus.z += (target.z - focus.z) * blend;
    C3D_FVec eye = FVec3_New(focus.x * 0.96f, 8.9f, focus.z - 12.2f);
    C3D_FVec look = FVec3_New(focus.x, 0.85f, focus.z + z_ahead);
    C3D_Mtx projection, view;
    Mtx_PerspTilt(&projection, 48.0f * PI / 180.0f, 400.0f / 240.0f, 0.35f, 236.0f, true);
    Mtx_LookAt(&view, eye, look, FVec3_New(0, 1, 0), true);
    Mtx_Multiply(&camera_matrix, &projection, &view);
}

static void actor_tri(Vec3 a, Vec3 b, Vec3 c, Color color)
{
    if (actor_count + 3 > MOTION_CAP)
        return;
    actor_positions[actor_count] = a;
    actor_colors[actor_count++] = color;
    actor_positions[actor_count] = b;
    actor_colors[actor_count++] = color;
    actor_positions[actor_count] = c;
    actor_colors[actor_count++] = color;
}

static Color uniform_color(PlayerColor c, int index)
{
    if (index == ZIDANE || c.uniform == 0 || c.uniform == 4)
        return RGB(c.r, c.g, c.b);
    bool keeper = is_keeper(index);
    bool red = team_of(index) != 0;
    Color kit;
    if (c.uniform == 1)
        kit = keeper ? (red ? RGB(248, 199, 60) : RGB(83, 232, 173))
                     : (red ? RGB(247, 64, 83) : RGB(69, 123, 245));
    else if (c.uniform == 2)
        kit = red ? RGB(51, 19, 43) : RGB(230, 232, 225);
    else
        kit = red ? RGB(236, 77, 107) : RGB(88, 144, 255);
    return RGB(kit.r * c.shade / 255, kit.g * c.shade / 255, kit.b * c.shade / 255);
}

static void model_draw(Model *m, int number, const Player *p)
{
    float fraction = player_motion_phase(p);
    unsigned count = m->frames[p->motion];
    float frame = fraction * (float)(count - 1);
    unsigned a = (unsigned)frame;
    unsigned b = a < count - 1 ? a + 1 : a;
    float blend = frame - (float)a;
    unsigned base = m->base[p->motion];
    const s16 *pose_a = m->poses + (base + a) * m->vertex_count * 3;
    const s16 *pose_b = m->poses + (base + b) * m->vertex_count * 3;
    float sine = sinf(p->heading), cosine = cosf(p->heading);
    Color tint[3000];
    float scale = number == ZIDANE ? 1.18f / 2048.0f : 1.11f / 2048.0f;
    for (unsigned i = 0; i < m->vertex_count; ++i) {
        float x = (pose_a[0] + (pose_b[0] - pose_a[0]) * blend) * scale;
        float y = (pose_a[1] + (pose_b[1] - pose_a[1]) * blend) * scale;
        float z = (pose_a[2] + (pose_b[2] - pose_a[2]) * blend) * scale;
        m->positions[i] = point(p->pos.x + x * cosine + z * sine,
                                y + 0.022f, p->pos.z + z * cosine - x * sine);
        tint[i] = uniform_color(m->colors[i], number);
        pose_a += 3;
        pose_b += 3;
    }
    for (unsigned i = 0; i < m->index_count; ++i) {
        unsigned index = m->indices[i];
        actor_positions[actor_count] = m->positions[index];
        actor_colors[actor_count++] = tint[index];
    }
}

static Vec3 ball_point(const Ball *b, float latitude, float longitude)
{
    const float radius = BALL_RADIUS * 1.28f;
    float x = cosf(latitude) * cosf(longitude);
    float y = sinf(latitude), z = cosf(latitude) * sinf(longitude);
    float roll = fmodf(b->roll, TAU), angle = b->roll_heading;
    float h = y * cosf(roll) - z * sinf(roll);
    float d = z * cosf(roll) + y * sinf(roll);
    return point(b->pos.x + radius * (x * cosf(angle) + d * sinf(angle)),
                 b->pos.y + 0.049f + radius * h,
                 b->pos.z + radius * (d * cosf(angle) - x * sinf(angle)));
}

static void ball_mesh(const Ball *b)
{
    const unsigned rings = 6, sides = 10;
    Vec3 vertices[7][11];
    for (unsigned row = 0; row <= rings; ++row)
        for (unsigned side = 0; side <= sides; ++side)
            vertices[row][side] = ball_point(b, -0.5f * PI + PI * (float)row / (float)rings,
                                            TAU * (float)side / (float)sides);
    for (unsigned ring = 0; ring < rings; ++ring) {
        for (unsigned side = 0; side < sides; ++side) {
            Vec3 a = vertices[ring][side], d = vertices[ring + 1][side + 1];
            float light = fminf(1.0f, fmaxf(0.50f, 0.78f + (d.y - b->pos.y - a.x + b->pos.x) * 0.86f));
            bool panel = (side + ring * 2) % 5 == 0;
            Color c = panel ? RGB(25, 36, 55) : RGB((u8)(254 * light), (u8)(250 * light), (u8)(231 * light));
            if (ring > 0)
                actor_tri(a, vertices[ring][side + 1], d, c);
            if (ring < rings - 1)
                actor_tri(a, d, vertices[ring + 1][side], c);
        }
    }
}

static void actor_markers(const Game *g)
{
    for (int i = 0; i < PLAYER_COUNT; ++i) {
        Vec2 p = g->players[i].pos;
        ellipse(&effects, p.x + 0.21f, 0.032f, p.z + 0.10f,
                0.71f, 0.42f, 10, RGBA(8, 23, 24, 110));
    }
    const Ball *ball = &g->ball;
    float height = ball->pos.y;
    ellipse(&effects, ball->pos.x + height * 0.24f, 0.044f, ball->pos.z + height * 0.10f,
            0.28f + height * 0.09f, 0.23f, 10, RGBA(8, 21, 26, 150));
    const Player *p = &g->players[ZIDANE];
    Color light = g->ball.owner == ZIDANE ? RGB(250, 218, 112) : RGB(92, 234, 255);
    arc(&effects, p->pos.x, p->pos.z, 0.73f, 0.059f, 0.095f, 0, TAU, 22, light);
    float h = p->skill == MOTION_SCISSOR && p->skill_length > 0.0f ? 2.99f : 2.58f;
    actor_tri(point(p->pos.x - 0.39f, h + 0.26f, p->pos.z),
              point(p->pos.x + 0.39f, h + 0.26f, p->pos.z),
              point(p->pos.x, h - 0.16f, p->pos.z), light);
    if (ball->owner < 0 && height > 0.84f) {
        arc(&effects, ball->pos.x, ball->pos.z, 0.47f, 0.061f, 0.075f, 0.0f, TAU, 16,
            RGB(244, 217, 117));
    }
}

void world_draw(const Game *g, float dt)
{
    camera(g, dt);
    effects.count = 0;
    actor_count = 0;
    for (int i = 0; i < PLAYER_COUNT; ++i) {
        const Player *p = &g->players[i];
        float ahead = p->pos.z - focus.z;
        if (ahead > -16.0f && fabsf(p->pos.x - focus.x) < 13.0f + 0.8f * fmaxf(0.0f, ahead))
            model_draw(i == ZIDANE ? &hero : &team, i, p);
    }
    ball_mesh(&g->ball);
    actor_markers(g);

    draw_state(&camera_matrix, true);
    draw_vertices(stadium, stadium_count, NULL);
    draw_vertices(&turf_mesh.verts[0], turf_mesh.count, &turf_art.tex);
    draw_vertices(stadium_details.verts, stadium_details.count, NULL);
    draw_vertices(effects.verts, effects.count, NULL);

    pica_bridge_begin(&camera_matrix);
    for (unsigned i = 0; i < actor_count; i += PICA_VERTICES_PER_DRAW) {
        unsigned count = actor_count - i;
        if (count > PICA_VERTICES_PER_DRAW)
            count = PICA_VERTICES_PER_DRAW;
        pica_bridge_draw(actor_positions + i, actor_colors + i, count);
    }
    pica_bridge_end(draw_program());
}
