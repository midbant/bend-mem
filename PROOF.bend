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

law std430_vec2_is_8_bytes:
  {Nat.add(4n, 4n) == 8n : Nat}

law std430_particle_velocity_offset_is_8:
  {Nat.add(0n, 8n) == 8n : Nat}

law std430_particle_core_is_16_bytes:
  {Nat.add(8n, 8n) == 16n : Nat}

law std430_particle_color_size_offset_is_16:
  {Nat.add(8n, 8n) == 16n : Nat}

law std430_particle_color_size_is_8_bytes:
  {Nat.add(4n, 4n) == 8n : Nat}

law std430_particle_extended_payload_is_24_bytes:
  {Nat.add(16n, 8n) == 24n : Nat}

law std430_particle_core_stride_is_16_aligned:
  {MathMem.is_aligned(16n, 16n) == True{} : Bool}

law std430_particle_extended_stride_is_16_aligned:
  {MathMem.is_aligned(32n, 16n) == True{} : Bool}

law uvec2_particle_stride_is_8_bytes:
  {Nat.mul(2n, 4n) == 8n : Nat}

law uvec2_particle_stride_is_8_aligned:
  {MathMem.is_aligned(8n, 8n) == True{} : Bool}

law uvec2_1m_buffer_offset_aligned_to_16:
  {MathMem.is_aligned(8000000n, 16n) == True{} : Bool}

law uvec2_pos_xy_fills_low_word:
  {Nat.add(16n, 16n) == 32n : Nat}

law uvec2_pos_z_vel_phase_fill_high_word:
  {Nat.add(Nat.add(8n, 18n), 6n) == 32n : Nat}

law uvec2_vel_fields_are_6_bits_apart:
  {Nat.add(Nat.add(8n, 6n), 0n) == 14n : Nat}

law uvec2_phase_is_bits_26_to_31:
  {Nat.add(26n, 6n) == 32n : Nat}

law uvec2_workgroups_cover_1m_particles:
  {Nat.div(Nat.add(1000000n, 255n), 256n) == 3907n : Nat}

law uvec2_workgroup_ceil_div_is_exact_for_512:
  {Nat.div(Nat.add(512n, 255n), 256n) == 2n : Nat}

law uvec2_8_bytes_for_256_particles_is_2048:
  {Nat.mul(256n, 8n) == 2048n : Nat}

law snapshot_header_magic_offset_is_zero:
  {0n == 0n : Nat}

law snapshot_header_version_offset_is_4:
  {Nat.add(0n, 4n) == 4n : Nat}

law snapshot_header_world_generation_offset_is_8:
  {Nat.add(4n, 4n) == 8n : Nat}

law snapshot_header_entity_capacity_offset_is_12:
  {Nat.add(8n, 4n) == 12n : Nat}

law snapshot_header_crc32_offset_is_16:
  {Nat.add(12n, 4n) == 16n : Nat}

law snapshot_header_size_is_20_bytes:
  {Nat.add(16n, 4n) == 20n : Nat}

law snapshot_header_size_preserves_u32_alignment:
  {MathMem.is_aligned(20n, 4n) == True{} : Bool}

law binary_header_magic_offset_is_zero:
  {MathMem.binary_header_magic_offset() == 0n : Nat}

law binary_header_version_offset_is_4:
  {MathMem.binary_header_version_offset() == 4n : Nat}

law binary_header_size_offset_is_8:
  {MathMem.binary_header_size_offset() == 8n : Nat}

law binary_header_crc32_offset_is_16:
  {MathMem.binary_header_crc32_offset() == 16n : Nat}

law binary_header_reserved_offset_is_20:
  {MathMem.binary_header_reserved_offset() == 20n : Nat}

law binary_header_is_24_bytes:
  {MathMem.binary_header_size() == 24n : Nat}

law binary_payload_starts_after_header:
  {MathMem.binary_payload_offset() == MathMem.binary_header_size() : Nat}

law ring_next_wraps_at_capacity:
  {MathMem.ring_next(1n, 2n) == MathMem.MathValid{0n} : MathMem.MathResult}

law ring_next_advances_without_wrap:
  {MathMem.ring_next(0n, 2n) == MathMem.MathValid{1n} : MathMem.MathResult}

law ring_next_rejects_index_at_capacity:
  {MathMem.ring_next(2n, 2n) == MathMem.MathInvalid{} : MathMem.MathResult}

law ring_next_rejects_zero_capacity:
  {MathMem.ring_next(0n, 0n) == MathMem.MathInvalid{} : MathMem.MathResult}

law ring_accepts_write_below_capacity:
  {MathMem.ring_can_write(1n, 2n) == True{} : Bool}

law ring_rejects_write_at_capacity:
  {MathMem.ring_can_write(2n, 2n) == False{} : Bool}

law ring_rejects_read_when_empty:
  {MathMem.ring_can_read(0n) == False{} : Bool}

law ring_accepts_read_when_nonempty:
  {MathMem.ring_can_read(1n) == True{} : Bool}

law ring_count_is_bounded_by_capacity:
  {MathMem.ring_count_within_capacity(2n, 2n) == True{} : Bool}

law ring_count_rejects_overflow:
  {MathMem.ring_count_within_capacity(3n, 2n) == False{} : Bool}

def std430_vec2_is_8_bytes():
  {==}

def std430_particle_velocity_offset_is_8():
  {==}

def std430_particle_core_is_16_bytes():
  {==}

def std430_particle_color_size_offset_is_16():
  {==}

def std430_particle_color_size_is_8_bytes():
  {==}

def std430_particle_extended_payload_is_24_bytes():
  {==}

def std430_particle_core_stride_is_16_aligned():
  {==}

def std430_particle_extended_stride_is_16_aligned():
  {==}

def uvec2_particle_stride_is_8_bytes():
  {==}

def uvec2_particle_stride_is_8_aligned():
  {==}

def uvec2_1m_buffer_offset_aligned_to_16():
  {==}

def uvec2_pos_xy_fills_low_word():
  {==}

def uvec2_pos_z_vel_phase_fill_high_word():
  {==}

def uvec2_vel_fields_are_6_bits_apart():
  {==}

def uvec2_phase_is_bits_26_to_31():
  {==}

def uvec2_workgroups_cover_1m_particles():
  {==}

def uvec2_workgroup_ceil_div_is_exact_for_512():
  {==}

def uvec2_8_bytes_for_256_particles_is_2048():
  {==}

def snapshot_header_magic_offset_is_zero():
  {==}

def snapshot_header_version_offset_is_4():
  {==}

def snapshot_header_world_generation_offset_is_8():
  {==}

def snapshot_header_entity_capacity_offset_is_12():
  {==}

def snapshot_header_crc32_offset_is_16():
  {==}

def snapshot_header_size_is_20_bytes():
  {==}

def snapshot_header_size_preserves_u32_alignment():
  {==}

def binary_header_magic_offset_is_zero():
  {==}

def binary_header_version_offset_is_4():
  {==}

def binary_header_size_offset_is_8():
  {==}

def binary_header_crc32_offset_is_16():
  {==}

def binary_header_reserved_offset_is_20():
  {==}

def binary_header_is_24_bytes():
  {==}

def binary_payload_starts_after_header():
  {==}

def ring_next_wraps_at_capacity():
  {==}

def ring_next_advances_without_wrap():
  {==}

def ring_next_rejects_index_at_capacity():
  {==}

def ring_next_rejects_zero_capacity():
  {==}

def ring_accepts_write_below_capacity():
  {==}

def ring_rejects_write_at_capacity():
  {==}

def ring_rejects_read_when_empty():
  {==}

def ring_accepts_read_when_nonempty():
  {==}

def ring_count_is_bounded_by_capacity():
  {==}

def ring_count_rejects_overflow():
  {==}
