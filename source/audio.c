#include "audio.h"
#include "game.h"

#include <3ds.h>
#include <stdio.h>

enum { CROWD, KICK, POST, GOAL, WHISTLE, CLIP_COUNT };

static const char *paths[] = {
    "romfs:/crowd.pcm", "romfs:/kick.pcm", "romfs:/post.pcm",
    "romfs:/goal.pcm", "romfs:/whistle.pcm"
};

typedef struct {
    s16 *pcm;
    ndspWaveBuf wave;
} Clip;

static Clip clips[CLIP_COUNT];
static bool active, crowd_started, crowd_playing;

static void load_clip(unsigned i)
{
    FILE *file = fopen(paths[i], "rb");
    if (!file)
        return;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return;
    }
    long size = ftell(file);
    if (size < 2 || size > 1000000 || size % 2 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return;
    }
    s16 *data = linearAlloc((size_t)size);
    if (data && fread(data, 1, (size_t)size, file) == (size_t)size) {
        DSP_FlushDataCache(data, size);
        clips[i].pcm = data;
        clips[i].wave.data_vaddr = data;
        clips[i].wave.nsamples = (u32)size / sizeof(s16);
        clips[i].wave.looping = i == CROWD;
        ndspChnReset(i);
        ndspChnSetRate(i, 22050.0f);
        ndspChnSetInterp(i, NDSP_INTERP_LINEAR);
        ndspChnSetFormat(i, NDSP_FORMAT_MONO_PCM16);
        float mix[12] = {0};
        mix[0] = mix[1] = i == CROWD ? 0.35f : 0.64f;
        ndspChnSetMix(i, mix);
    } else if (data) {
        linearFree(data);
    }
    fclose(file);
}

void audio_init(void)
{
    if (R_FAILED(ndspInit()))
        return;
    active = true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    for (unsigned i = 0; i < CLIP_COUNT; ++i)
        load_clip(i);
}

void audio_exit(void)
{
    if (!active)
        return;
    for (unsigned i = 0; i < CLIP_COUNT; ++i)
        ndspChnReset(i);
    ndspExit();
    for (unsigned i = 0; i < CLIP_COUNT; ++i)
        if (clips[i].pcm)
            linearFree(clips[i].pcm);
}

void audio_crowd(bool playing)
{
    if (!active || !clips[CROWD].pcm || crowd_playing == playing)
        return;
    crowd_playing = playing;
    if (playing && !crowd_started) {
        ndspChnWaveBufAdd(CROWD, &clips[CROWD].wave);
        crowd_started = true;
    }
    ndspChnSetPaused(CROWD, !playing);
}

static void play(unsigned i)
{
    if (!clips[i].pcm)
        return;
    ndspChnWaveBufClear(i);
    ndspChnWaveBufAdd(i, &clips[i].wave);
}

void audio_cues(unsigned cues)
{
    if (!active)
        return;
    if (cues & (CUE_KICK | CUE_STEAL))
        play(KICK);
    if (cues & CUE_POST)
        play(POST);
    if (cues & CUE_GOAL)
        play(GOAL);
    if (cues & CUE_WHISTLE)
        play(WHISTLE);
}
