#include "audio.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "asset_io.h"
#include "miniaudio.h"

#define AUDIO_ENGINE_CHANNELS 2u
#define AUDIO_ENGINE_RATE 48000u
#define AUDIO_CHUNK_FRAMES 4096u

struct audio_engine {
    ma_engine engine;
};

static int engine_init(audio_engine **out, ma_bool32 no_device)
{
    audio_engine *e;
    ma_engine_config cfg;
    ma_result r;

    if (out == NULL) {
        return EINVAL;
    }
    *out = NULL;
    e = calloc(1, sizeof *e);
    if (e == NULL) {
        return ENOMEM;
    }
    cfg = ma_engine_config_init();
    cfg.noDevice = no_device;
    cfg.channels = AUDIO_ENGINE_CHANNELS;
    cfg.sampleRate = AUDIO_ENGINE_RATE;
    r = ma_engine_init(&cfg, &e->engine);
    if (r != MA_SUCCESS) {
        free(e);
        return no_device ? EIO : ENODEV;
    }
    *out = e;
    return 0;
}

int audio_engine_create_headless(audio_engine **out)
{
    return engine_init(out, MA_TRUE);
}

int audio_engine_create_device(audio_engine **out)
{
    return engine_init(out, MA_FALSE);
}

void audio_engine_destroy(audio_engine *engine)
{
    if (engine == NULL) {
        return;
    }
    ma_engine_uninit(&engine->engine);
    free(engine);
}

int audio_engine_play_file(audio_engine *engine, const char *root, const char *rel)
{
    char path[ASSET_PATH_MAX];
    ma_result r;
    int rc;

    if (engine == NULL) {
        return EINVAL;
    }
    rc = asset_join_path(root, rel, path, sizeof path);
    if (rc != 0) {
        return rc;
    }
    r = ma_engine_play_sound(&engine->engine, path, NULL);
    if (r == MA_SUCCESS) {
        return 0;
    }
    return r == MA_DOES_NOT_EXIST ? ENOENT : (r == MA_INVALID_FILE ? EINVAL : EIO);
}

uint32_t audio_engine_render(audio_engine *engine, float *out, uint32_t frames)
{
    ma_uint64 got = 0;

    if (engine == NULL || out == NULL || frames == 0) {
        return 0;
    }
    if (ma_engine_read_pcm_frames(&engine->engine, out, frames, &got) != MA_SUCCESS) {
        return 0;
    }
    return (uint32_t)got;
}

void audio_pcm_free(audio_pcm *pcm)
{
    if (pcm == NULL) {
        return;
    }
    free(pcm->samples);
    memset(pcm, 0, sizeof *pcm);
}

int audio_decode_file(const char *root, const char *rel, audio_pcm *out)
{
    char path[ASSET_PATH_MAX];
    unsigned char *bytes = NULL;
    size_t nbytes = 0;
    ma_decoder_config cfg;
    ma_decoder dec;
    ma_format fmt;
    ma_uint32 channels = 0;
    ma_uint32 rate = 0;
    float *samples = NULL;
    uint64_t frames = 0;
    uint64_t cap_frames = 0;
    float chunk[AUDIO_CHUNK_FRAMES * 8u];
    int rc;
    int dec_ready = 0;

    if (out == NULL) {
        return EINVAL;
    }
    memset(out, 0, sizeof *out);

    rc = asset_join_path(root, rel, path, sizeof path);
    if (rc == 0) {
        rc = asset_read_file(path, &bytes, &nbytes);
    }
    if (rc != 0) {
        return rc;
    }

    cfg = ma_decoder_config_init(ma_format_f32, 0, 0);
    if (ma_decoder_init_memory(bytes, nbytes, &cfg, &dec) != MA_SUCCESS) {
        free(bytes);
        return EINVAL;
    }
    dec_ready = 1;
    if (ma_decoder_get_data_format(&dec, &fmt, &channels, &rate, NULL, 0) != MA_SUCCESS ||
        channels == 0 || channels > 8u) {
        rc = EINVAL;
    }

    while (rc == 0) {
        ma_uint64 got = 0;
        ma_result r = ma_decoder_read_pcm_frames(&dec, chunk, AUDIO_CHUNK_FRAMES, &got);

        if (r != MA_SUCCESS && r != MA_AT_END) {
            rc = EIO;
            break;
        }
        if (got == 0) {
            break;
        }
        if (frames + got > AUDIO_MAX_PCM_BYTES / (channels * sizeof(float))) {
            rc = ENOSPC;
            break;
        }
        if (frames + got > cap_frames) {
            uint64_t ncap = cap_frames == 0 ? AUDIO_CHUNK_FRAMES * 4u : cap_frames * 2u;
            float *p;

            if (ncap < frames + got) {
                ncap = frames + got;
            }
            p = realloc(samples, (size_t)(ncap * channels * sizeof(float)));
            if (p == NULL) {
                rc = ENOMEM;
                break;
            }
            samples = p;
            cap_frames = ncap;
        }
        memcpy(samples + frames * channels, chunk, (size_t)(got * channels * sizeof(float)));
        frames += got;
    }

    if (dec_ready) {
        ma_decoder_uninit(&dec);
    }
    free(bytes);
    if (rc == 0 && frames == 0) {
        rc = EINVAL;
    }
    if (rc != 0) {
        free(samples);
        return rc;
    }
    out->samples = samples;
    out->frames = (uint32_t)frames;
    out->channels = channels;
    out->sample_rate = rate;
    return 0;
}
