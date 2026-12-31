import Base

def ring_create(arena: U32, capacity: U32, item_size: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_ring.c"

def ring_write(ring: U32, buffer: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/io_ring.c"

def ring_read(ring: U32, buffer: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/io_ring.c"

def ring_count(ring: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_ring.c"

def ring_destroy(ring: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/io_ring.c"
