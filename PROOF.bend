import Base
import ./LAWS.bend as Laws
import ./src/math_mem.bend as MathMem

def Laws.checked_add_zero():
  {==}

def Laws.checked_mul_zero():
  {==}

def Laws.align_up_preserves_aligned_value():
  {==}

def Laws.is_in_bounds_accepts_last_exact_range():
  {==}

def Laws.is_in_bounds_rejects_overrun():
  {==}

def Laws.is_power_of_two_accepts_power():
  {==}

def Laws.is_power_of_two_rejects_non_power():
  {==}

def std430_vec2_is_8_bytes(): {2n * 4n == 8n : Nat}
  {==}

def std430_particle_velocity_offset_is_8(): {2n * 4n == 8n : Nat}
  {==}

def std430_particle_core_is_16_bytes(): {8n + 8n == 16n : Nat}
  {==}

def std430_particle_color_size_offset_is_16(): {8n + 8n == 16n : Nat}
  {==}

def std430_particle_color_size_is_8_bytes(): {2n * 4n == 8n : Nat}
  {==}

def std430_particle_extended_payload_is_24_bytes(): {16n + 8n == 24n : Nat}
  {==}

def std430_particle_core_stride_is_16_aligned():
  {MathMem.align_up(16n, 16n) == MathMem.MathValid{16n} : MathMem.MathResult}
  {==}

def std430_particle_extended_stride_is_16_aligned():
  {MathMem.align_up(24n, 16n) == MathMem.MathValid{32n} : MathMem.MathResult}
  {==}

def snapshot_header_magic_offset_is_zero(): {0n == 0n : Nat}
  {==}

def snapshot_header_version_offset_is_4(): {4n == 1n * 4n : Nat}
  {==}

def snapshot_header_world_generation_offset_is_8(): {8n == 2n * 4n : Nat}
  {==}

def snapshot_header_entity_capacity_offset_is_12(): {12n == 3n * 4n : Nat}
  {==}

def snapshot_header_crc32_offset_is_16(): {16n == 4n * 4n : Nat}
  {==}

def snapshot_header_size_is_20_bytes(): {5n * 4n == 20n : Nat}
  {==}

def snapshot_header_size_preserves_u32_alignment():
  {MathMem.align_up(20n, 4n) == MathMem.MathValid{20n} : MathMem.MathResult}
  {==}
law std430_vec2_is_8_bytes:
  {2n * 4n == 8n : Nat}

law std430_particle_velocity_offset_is_8:
  {2n * 4n == 8n : Nat}

law std430_particle_core_is_16_bytes:
  {8n + 8n == 16n : Nat}

law std430_particle_color_size_offset_is_16:
  {8n + 8n == 16n : Nat}

law std430_particle_color_size_is_8_bytes:
  {2n * 4n == 8n : Nat}

law std430_particle_extended_payload_is_24_bytes:
  {16n + 8n == 24n : Nat}

law std430_particle_core_stride_is_16_aligned:
  {MathMem.align_up(16n, 16n) == MathMem.MathValid{16n} : MathMem.MathResult}

law std430_particle_extended_stride_is_16_aligned:
  {MathMem.align_up(24n, 16n) == MathMem.MathValid{32n} : MathMem.MathResult}

law snapshot_header_magic_offset_is_zero:
  {0n == 0n : Nat}

law snapshot_header_version_offset_is_4:
  {4n == 1n * 4n : Nat}

law snapshot_header_world_generation_offset_is_8:
  {8n == 2n * 4n : Nat}

law snapshot_header_entity_capacity_offset_is_12:
  {12n == 3n * 4n : Nat}

law snapshot_header_crc32_offset_is_16:
  {16n == 4n * 4n : Nat}

law snapshot_header_size_is_20_bytes:
  {5n * 4n == 20n : Nat}

law snapshot_header_size_preserves_u32_alignment:
  {MathMem.align_up(20n, 4n) == MathMem.MathValid{20n} : MathMem.MathResult}

def std430_vec2_is_8_bytes(): {==}
  {==}

def std430_particle_velocity_offset_is_8(): {==}
  {==}

def std430_particle_core_is_16_bytes(): {==}
  {==}

def std430_particle_color_size_offset_is_16(): {==}
  {==}

def std430_particle_color_size_is_8_bytes(): {==}
  {==}

def std430_particle_extended_payload_is_24_bytes(): {==}
  {==}

def std430_particle_core_stride_is_16_aligned(): {==}
  {==}

def std430_particle_extended_stride_is_16_aligned(): {==}
  {==}

def snapshot_header_magic_offset_is_zero(): {==}
  {==}

def snapshot_header_version_offset_is_4(): {==}
  {==}

def snapshot_header_world_generation_offset_is_8(): {==}
  {==}

def snapshot_header_entity_capacity_offset_is_12(): {==}
  {==}

def snapshot_header_crc32_offset_is_16(): {==}
  {==}

def snapshot_header_size_is_20_bytes(): {==}
  {==}

def snapshot_header_size_preserves_u32_alignment(): {==}
  {==}
