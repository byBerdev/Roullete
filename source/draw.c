#include "draw.h"
#include "surface_shbin.h"

#include <stdio.h>

static DVLB_s *binary;
static shaderProgram_s shader;
static C3D_AttrInfo attributes;
static int mvp_id;

bool draw_init(void)
{
    binary = DVLB_ParseFile((u32 *)surface_shbin, surface_shbin_size);
    if (!binary)
        return false;
    shaderProgramInit(&shader);
    shaderProgramSetVsh(&shader, &binary->DVLE[0]);
    mvp_id = shaderInstanceGetUniformLocation(shader.vertexShader, "mvp");
    AttrInfo_Init(&attributes);
    AttrInfo_AddLoader(&attributes, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(&attributes, 1, GPU_UNSIGNED_BYTE, 4);
    AttrInfo_AddLoader(&attributes, 2, GPU_FLOAT, 2);
    return mvp_id >= 0;
}

void draw_exit(void)
{
    if (binary) {
        shaderProgramFree(&shader);
        DVLB_Free(binary);
    }
}

shaderProgram_s *draw_program(void) { return &shader; }

bool art_load(Art *art, const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return false;
    Tex3DS_Texture data = Tex3DS_TextureImportStdio(file, &art->tex, NULL, false);
    fclose(file);
    if (!data)
        return false;
    art->area = *Tex3DS_GetSubTexture(data, 0);
    Tex3DS_TextureFree(data);
    C3D_TexSetFilter(&art->tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&art->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    art->loaded = true;
    return true;
}

void art_free(Art *art)
{
    if (art->loaded)
        C3D_TexDelete(&art->tex);
}

void draw_state(const C3D_Mtx *matrix, bool depth)
{
    C3D_BindProgram(&shader);
    C3D_SetAttrInfo(&attributes);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, mvp_id, matrix);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_DepthMap(true, -1.0f, 0.0f);
    C3D_DepthTest(depth, GPU_GEQUAL, depth ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                   GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
    for (int stage = 1; stage < 6; ++stage)
        C3D_TexEnvInit(C3D_GetTexEnv(stage));
}

void draw_vertices(const Vertex *vertices, unsigned count, C3D_Tex *texture)
{
    if (!count)
        return;
    C3D_BufInfo buffers;
    BufInfo_Init(&buffers);
    BufInfo_Add(&buffers, vertices, sizeof(Vertex), 3, 0x210);
    C3D_SetBufInfo(&buffers);

    C3D_TexBind(0, texture);
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    if (texture) {
        C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, GPU_TEXTURE0, 0);
        C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    } else {
        C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, 0, 0);
    }
    C3D_DrawArrays(GPU_TRIANGLES, 0, count);
}
