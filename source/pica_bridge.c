#include "pica_bridge.h"

#include "internal.h"

extern const u8 vshader_shbin[];
extern const u32 vshader_shbin_size;

static picaGLState state;
static DVLB_s *vertex_shader;

bool pica_bridge_init(void)
{
    vertex_shader = DVLB_ParseFile((u32 *)vshader_shbin, vshader_shbin_size);
    if (!vertex_shader)
        return false;
    pglState = &state;
    shaderProgramInit(&state.basicShader);
    shaderProgramSetVsh(&state.basicShader, &vertex_shader->DVLE[0]);

    for (int i = 0; i < 4; ++i)
        _picaTextureEnvReset(&state.texenv[i]);
    TextureEnv *plain = &state.texenv[PGL_TEXENV_UNTEXTURED];
    plain->src_rgb = GPU_TEVSOURCES(GPU_PRIMARY_COLOR, 0, 0);
    plain->src_alpha = plain->src_rgb;
    state.display = GFX_TOP;
    state.writeMask = GPU_WRITE_ALL;
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glDepthRange(1.0, 0.0);
    return true;
}

void pica_bridge_exit(void)
{
    if (vertex_shader) {
        shaderProgramFree(&state.basicShader);
        DVLB_Free(vertex_shader);
        pglState = NULL;
    }
}

void pica_bridge_begin(const C3D_Mtx *view_projection)
{
    /* Citro3D has already bound the top framebuffer and its command list.
       picaGL supplies the draw commands here, with no queue or targets of its own. */
    shaderProgramUse(&state.basicShader);
    _picaAttribBuffersLocation((const void *)__ctru_linear_heap);
    for (int stage = 1; stage < 6; ++stage)
        _picaTextureEnvSet(stage, &state.texenv[PGL_TEXENV_DUMMY]);

    glViewport(0, 0, 400, 240);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    float matrix[16];
    for (int row = 0; row < 4; ++row) {
        const C3D_FVec v = view_projection->r[row];
        matrix[row] = v.x;
        matrix[row + 4] = v.y;
        matrix[row + 8] = v.z;
        matrix[row + 12] = v.w;
    }
    glLoadMatrixf(matrix);
    state.changes = 0xFFFFFFFFu;
    state.batchedDraws = 0;
}

void pica_bridge_draw(const Vec3 *positions, const Color *colors, unsigned count)
{
    /* Linear inputs and the per-draw size limit prevent upstream glFlush(). */
    if (count == 0 || count > PICA_VERTICES_PER_DRAW)
        return;
    glVertexPointer(3, GL_FLOAT, 0, positions);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, colors);
    glDrawArrays(GL_TRIANGLES, 0, count);
}

void pica_bridge_end(shaderProgram_s *citro_shader)
{
    /* Mark the Citro3D shader code and attribute layout for re-upload. */
    C3D_BindProgram(&state.basicShader);
    C3D_BindProgram(citro_shader);
}
