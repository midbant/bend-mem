#ifndef BEND_PARTICLE_CODEC_H
#define BEND_PARTICLE_CODEC_H

#include <stdint.h>

/*
 * 64-bit particle word, stored as a uvec2 (x = low word, y = high word).
 *
 *   x (lo): bits  0..15  pos.x  unorm16 over [-1, 1]
 *           bits 16..31  pos.y  unorm16 over [-1, 1]
 *   y (hi): bits  0..7   pos.z  unorm8  over [-1, 1]
 *           bits  8..13  vel.x  snorm6  over [-PARTICLE_VEL_MAX, PARTICLE_VEL_MAX]
 *           bits 14..19  vel.y  snorm6  over [-PARTICLE_VEL_MAX, PARTICLE_VEL_MAX]
 *           bits 20..25  vel.z  snorm6  over [-PARTICLE_VEL_MAX, PARTICLE_VEL_MAX]
 *           bits 26..31  phase  (0..63, used as colour index)
 *
 * The GLSL shader examples/gpu_compute_1m/particles_1m.comp implements the same layout.
 */

#define PARTICLE_COUNT_1M 1000000u
#define PARTICLE_WORKGROUP_SIZE 256u
#define PARTICLE_BYTES 8u
#define PARTICLE_VEL_MAX 0.02f

typedef struct ParticleWord {
    uint32_t x;
    uint32_t y;
} ParticleWord;

typedef struct ParticleState {
    float px;
    float py;
    float pz;
    float vx;
    float vy;
    float vz;
    uint32_t phase;
} ParticleState;

ParticleWord particle_pack(const ParticleState *state);
void particle_unpack(ParticleWord word, ParticleState *state);
void particle_init(uint32_t index, ParticleState *state);
void particle_step(ParticleState *state, float dt);

/* CPU reference over a word array; mirrors the init and step compute passes. */
void particle_init_words(ParticleWord *words, uint32_t count);
void particle_step_words(ParticleWord *words, uint32_t count, uint32_t steps, float dt);

#endif
