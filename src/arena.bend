# Deterministic Arena & Pool memory allocators for Bend 2 with C FFI and verified math laws.
# Native C layer & build instructions: https://github.com/midbant/bend-mem

import Base

type ArenaCheckpoint is Data:
  Checkpoint{arena_id: U32, offset: U32}

def create(capacity: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./arena.c"

def alloc(handle: U32, size: U32, alignment: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./arena.c"

def checkpoint(handle: U32) -> IO(Result<&1, &1, U32 & String, ArenaCheckpoint>):
  import "./arena.c"

def restore_raw(handle: U32, checkpoint_arena: U32, checkpoint_offset: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./arena.c"

def restore(handle: U32, checkpoint: ArenaCheckpoint) -> IO(Result<&1, &1, U32 & String, Unit>):
  match checkpoint:
    case Checkpoint{checkpoint_arena, checkpoint_offset}:
      restore_raw(handle, checkpoint_arena, checkpoint_offset)

def reset(handle: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./arena.c"

def destroy(handle: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./arena.c"
