#ifndef ROULLETE_AUDIO_H
#define ROULLETE_AUDIO_H

#include <stdbool.h>

void audio_init(void);
void audio_exit(void);
void audio_crowd(bool playing);
void audio_cues(unsigned cues);

#endif
