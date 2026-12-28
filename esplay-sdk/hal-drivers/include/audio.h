#pragma once

#include <stdint.h>

#define I2S_NUM I2S_NUM_0
#define VOLUME_LEVEL_COUNT (100)

void audio_init(int sample_rate);
void audio_submit(int16_t *stereoAudioBuffer, int frameCount);
void audio_terminate(void);
void audio_resume(void);
int audio_volume_get(void);
void audio_volume_set(int value);
void audio_amp_enable(void);
void audio_amp_disable(void);
