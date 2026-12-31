import Base
import ./io_ring.bend as Ring

def init(width: U32, height: U32, title_id: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def init_vk(width: U32, height: U32, title_id: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def poll(window: U32, arena: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def should_close(window: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def delta_time(window: U32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "../native/io_glfw.c"

def shutdown(window: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/io_glfw.c"

def event_type(window: U32, index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def event_key(window: U32, index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def event_x(window: U32, index: U32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "../native/io_glfw.c"

def event_y(window: U32, index: U32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "../native/io_glfw.c"

def event_button(window: U32, index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def event_action(window: U32, index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def event_width(window: U32, index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def event_height(window: U32, index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_glfw.c"

def ring_create(arena: U32, capacity: U32, item_size: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  Ring.ring_create(arena, capacity, item_size)

def ring_write(ring: U32, buffer: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  Ring.ring_write(ring, buffer)

def ring_read(ring: U32, buffer: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  Ring.ring_read(ring, buffer)

def ring_count(ring: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  Ring.ring_count(ring)

def ring_destroy(ring: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  Ring.ring_destroy(ring)
