import Base

def particle_count() -> U32:
  1000000

def particle_stride_bytes() -> U32:
  8

def particle_words() -> U32:
  U32.mul(particle_count(), 2)

def workgroup_size() -> U32:
  256

def workgroups() -> U32:
  U32.div(U32.add(particle_count(), 255), 256)

def vram_budget_percent() -> U32:
  80
