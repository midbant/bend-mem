#define _XOPEN_SOURCE 700

#include <errno.h>
#include <ftw.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "asset_io.h"
#include "audio.h"

static int failures = 0;

#define CHECK(cond, msg)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg); \
            failures++;                                                   \
        }                                                                 \
    } while (0)

#define TONE_FRAMES 800u
#define TONE_RATE 8000u
#define TONE_PI 3.14159265358979323846

static void put_le32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static void put_le16(unsigned char *p, uint16_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

/* 16-bit mono PCM WAV with a 440 Hz tone, built in memory. */
static int write_tone_wav(const char *dir, const char *name)
{
    unsigned char *buf;
    size_t data_bytes = TONE_FRAMES * 2u;
    size_t total = 44u + data_bytes;
    char path[ASSET_PATH_MAX];
    FILE *f;
    uint32_t i;

    buf = malloc(total);
    if (buf == NULL) {
        return -1;
    }
    memcpy(buf, "RIFF", 4);
    put_le32(buf + 4, (uint32_t)(total - 8u));
    memcpy(buf + 8, "WAVEfmt ", 8);
    put_le32(buf + 16, 16);
    put_le16(buf + 20, 1);
    put_le16(buf + 22, 1);
    put_le32(buf + 24, TONE_RATE);
    put_le32(buf + 28, TONE_RATE * 2u);
    put_le16(buf + 32, 2);
    put_le16(buf + 34, 16);
    memcpy(buf + 36, "data", 4);
    put_le32(buf + 40, (uint32_t)data_bytes);
    for (i = 0; i < TONE_FRAMES; i++) {
        double s = sin(2.0 * TONE_PI * 440.0 * (double)i / (double)TONE_RATE);
        int16_t v = (int16_t)(s * 16000.0);
        put_le16(buf + 44 + i * 2u, (uint16_t)v);
    }
    snprintf(path, sizeof path, "%s/%s", dir, name);
    f = fopen(path, "wb");
    if (f == NULL) {
        free(buf);
        return -1;
    }
    fwrite(buf, 1, total, f);
    free(buf);
    return fclose(f);
}

static float rms(const float *s, size_t n)
{
    double acc = 0.0;
    size_t i;

    for (i = 0; i < n; i++) {
        acc += (double)s[i] * (double)s[i];
    }
    return n ? (float)sqrt(acc / (double)n) : 0.0f;
}

static void test_decode(const char *dir)
{
    audio_pcm pcm;

    CHECK(write_tone_wav(dir, "tone.wav") == 0, "write tone.wav");
    CHECK(audio_decode_file(dir, "tone.wav", &pcm) == 0, "WAV decodes to float PCM");
    CHECK(pcm.frames == TONE_FRAMES && pcm.channels == 1 && pcm.sample_rate == TONE_RATE,
          "decoded format matches the file");
    CHECK(rms(pcm.samples, pcm.frames) > 0.1f, "decoded tone is not silent");
    audio_pcm_free(&pcm);

    CHECK(audio_decode_file(dir, "../tone.wav", &pcm) == EINVAL, "decode rejects '..' path");
    CHECK(audio_decode_file(dir, "missing.wav", &pcm) == ENOENT, "decode missing file -> ENOENT");
}

static void test_bad_audio(const char *dir)
{
    audio_pcm pcm;
    char path[ASSET_PATH_MAX];
    FILE *f;

    snprintf(path, sizeof path, "%s/junk.wav", dir);
    f = fopen(path, "wb");
    CHECK(f != NULL, "create junk.wav");
    if (f != NULL) {
        fputs("RIFF but not really a wave file", f);
        fclose(f);
    }
    CHECK(audio_decode_file(dir, "junk.wav", &pcm) == EINVAL, "corrupt audio -> EINVAL");
}

static void test_headless_playback(const char *dir)
{
    audio_engine *e = NULL;
    float out[4800 * 2];
    uint32_t got;
    float level;

    CHECK(audio_engine_create_headless(&e) == 0 && e != NULL, "headless engine initializes");
    if (e == NULL) {
        return;
    }
    CHECK(audio_engine_play_file(e, dir, "missing.wav") == ENOENT, "play missing file -> ENOENT");
    CHECK(audio_engine_play_file(e, dir, "tone.wav") == 0, "play_file accepts the tone");
    got = audio_engine_render(e, out, 4800);
    CHECK(got == 4800, "headless render produces the requested frames");
    level = rms(out, (size_t)got * 2u);
    CHECK(level > 0.01f, "rendered mix contains the playing tone (no device)");
    audio_engine_destroy(e);
}

static void test_device_open(void)
{
    audio_engine *e = NULL;
    int rc = audio_engine_create_device(&e);

    /* Sandboxes usually have no sound card; either outcome is valid, but it must not crash. */
    CHECK(rc == 0 || rc == ENODEV, "device engine returns 0 or ENODEV");
    audio_engine_destroy(e);
}

static int remove_entry(const char *path, const struct stat *sb, int flag, struct FTW *ftw)
{
    (void)sb;
    (void)flag;
    (void)ftw;
    return remove(path);
}

int main(void)
{
    char tmpl[] = "/tmp/bend-audio-XXXXXX";
    char *dir = mkdtemp(tmpl);

    if (dir == NULL) {
        fprintf(stderr, "FAIL: mkdtemp\n");
        return 1;
    }
    test_decode(dir);
    test_bad_audio(dir);
    test_headless_playback(dir);
    test_device_open();

    nftw(dir, remove_entry, 16, FTW_DEPTH | FTW_PHYS);
    if (failures) {
        fprintf(stderr, "%d audio check(s) failed\n", failures);
        return 1;
    }
    printf("audio tests passed (decode + headless render; no playback device checked)\n");
    return 0;
}
