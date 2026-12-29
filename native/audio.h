#ifndef BEND_AUDIO_H
#define BEND_AUDIO_H

#include <stdint.h>

/* Optional module: requires third_party/miniaudio and is not part of core/io/ecs. */

#define AUDIO_MAX_PCM_BYTES (256u * 1024u * 1024u)

typedef struct audio_engine audio_engine;

/* Interleaved float32 samples in the file's native channel count and rate. */
typedef struct audio_pcm {
    float *samples; /* malloc'd; release with audio_pcm_free() */
    uint32_t frames;
    uint32_t channels;
    uint32_t sample_rate;
} audio_pcm;

/* Engine without an audio device: render with audio_engine_render(). Returns 0 or EINVAL/ENOMEM. */
int audio_engine_create_headless(audio_engine **out);

/* Engine on the default playback device. Returns ENODEV when no device can be opened. */
int audio_engine_create_device(audio_engine **out);

void audio_engine_destroy(audio_engine *engine);

/* Starts a fire-and-forget sound. rel must pass asset_rel_path_is_safe(). Returns ENOENT,
 * EINVAL, or EIO. Playback streams from disk, so AUDIO_MAX_PCM_BYTES does not apply here. */
int audio_engine_play_file(audio_engine *engine, const char *root, const char *rel);

/* Renders stereo float32 frames into out (frames * 2 floats). Returns frames produced. */
uint32_t audio_engine_render(audio_engine *engine, float *out, uint32_t frames);

int audio_decode_file(const char *root, const char *rel, audio_pcm *out);
void audio_pcm_free(audio_pcm *pcm);

#endif
