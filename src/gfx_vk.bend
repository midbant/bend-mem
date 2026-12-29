import Base

def init(window_handle: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/gfx_vk.c"

def begin_frame(gfx_handle: U32, r: F32, g: F32, b: F32, a: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def create_shader(gfx_handle: U32, vs_path: String, fs_path: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/gfx_vk.c"

def bind_instance_buffer(gfx_handle: U32, mem_buffer_handle: U32, stride_bytes: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/gfx_vk.c"

def draw_instanced(gfx_handle: U32, shader_handle: U32, gpu_buf_handle: U32, instance_count: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def create_points_pipeline(gfx_handle: U32, vs_path: String, fs_path: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/gfx_vk.c"

def set_orbit_camera(gfx_handle: U32, yaw: F32, pitch: F32, distance: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def draw_points(gfx_handle: U32, points_handle: U32, particles_buf_handle: U32, particle_count: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def end_frame(gfx_handle: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def shutdown(gfx_handle: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def draw_rect(gfx_handle: U32, x: F32, y: F32, w: F32, h: F32, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def draw_text(gfx_handle: U32, x: F32, y: F32, text: String, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def draw_graph(gfx_handle: U32, x: F32, y: F32, w: F32, h: F32, samples_buf: U32, count: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def create_compute_pipeline(gfx_handle: U32, spirv_path: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/gfx_vk.c"

def bind_compute_buffer(gfx_handle: U32, pipeline_handle: U32, binding: U32, buffer_handle: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"

def dispatch_compute(gfx_handle: U32, pipeline_handle: U32, gx: U32, gy: U32, gz: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/gfx_vk.c"
