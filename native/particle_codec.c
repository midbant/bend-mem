#include "particle_codec.h"

static float clamp_unit(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static uint32_t quantize_unorm(float v, float scale)
{
    float q = clamp_unit(v, 0.0f, 1.0f) * scale + 0.5f;
    return (uint32_t)q;
}

static float dequantize_unorm(uint32_t q, float scale)
{
    return (float)q / scale;
}

static uint32_t encode_snorm6(float v)
{
    float n = clamp_unit(v / PARTICLE_VEL_MAX, -1.0f, 1.0f) * 31.0f;
    int32_t q = (int32_t)(n >= 0.0f ? n + 0.5f : n - 0.5f);
    return (uint32_t)q & 63u;
}

static float decode_snorm6(uint32_t bits)
{
    int32_t q = (int32_t)(bits & 63u);
    if (q >= 32) q -= 64;
    return (float)q / 31.0f * PARTICLE_VEL_MAX;
}

static void reflect_axis(float *pos, float *vel)
{
    if (*pos > 1.0f) {
        *pos = 2.0f - *pos;
        *vel = -*vel;
    } else if (*pos < -1.0f) {
        *pos = -2.0f - *pos;
        *vel = -*vel;
    }
    *pos = clamp_unit(*pos, -1.0f, 1.0f);
}

static uint32_t hash_u32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static float hash_unit(uint32_t seed)
{
    return (float)hash_u32(seed) * (1.0f / 4294967296.0f);
}

ParticleWord particle_pack(const ParticleState *state)
{
    ParticleWord word;
    uint32_t x = quantize_unorm(state->px * 0.5f + 0.5f, 65535.0f);
    uint32_t y = quantize_unorm(state->py * 0.5f + 0.5f, 65535.0f);
    uint32_t z = quantize_unorm(state->pz * 0.5f + 0.5f, 255.0f);
    word.x = x | (y << 16);
    word.y = z
        | (encode_snorm6(state->vx) << 8)
        | (encode_snorm6(state->vy) << 14)
        | (encode_snorm6(state->vz) << 20)
        | ((state->phase & 63u) << 26);
    return word;
}

void particle_unpack(ParticleWord word, ParticleState *state)
{
    state->px = dequantize_unorm(word.x & 0xFFFFu, 65535.0f) * 2.0f - 1.0f;
    state->py = dequantize_unorm(word.x >> 16, 65535.0f) * 2.0f - 1.0f;
    state->pz = dequantize_unorm(word.y & 0xFFu, 255.0f) * 2.0f - 1.0f;
    state->vx = decode_snorm6(word.y >> 8);
    state->vy = decode_snorm6(word.y >> 14);
    state->vz = decode_snorm6(word.y >> 20);
    state->phase = word.y >> 26;
}

void particle_init(uint32_t index, ParticleState *state)
{
    uint32_t base = index * 8u;
    state->px = hash_unit(base + 0u) * 2.0f - 1.0f;
    state->py = hash_unit(base + 1u) * 2.0f - 1.0f;
    state->pz = hash_unit(base + 2u) * 2.0f - 1.0f;
    state->vx = (hash_unit(base + 3u) * 2.0f - 1.0f) * PARTICLE_VEL_MAX * 0.25f;
    state->vy = (hash_unit(base + 4u) * 2.0f - 1.0f) * PARTICLE_VEL_MAX * 0.25f;
    state->vz = (hash_unit(base + 5u) * 2.0f - 1.0f) * PARTICLE_VEL_MAX * 0.25f;
    state->phase = index & 63u;
}

void particle_step(ParticleState *state, float dt)
{
    state->px += state->vx * dt;
    state->py += state->vy * dt;
    state->pz += state->vz * dt;
    reflect_axis(&state->px, &state->vx);
    reflect_axis(&state->py, &state->vy);
    reflect_axis(&state->pz, &state->vz);
}

void particle_init_words(ParticleWord *words, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        ParticleState s;
        particle_init(i, &s);
        words[i] = particle_pack(&s);
    }
}

void particle_step_words(ParticleWord *words, uint32_t count, uint32_t steps, float dt)
{
    for (uint32_t s = 0; s < steps; ++s) {
        for (uint32_t i = 0; i < count; ++i) {
            ParticleState p;
            particle_unpack(words[i], &p);
            particle_step(&p, dt);
            words[i] = particle_pack(&p);
        }
    }
}
