import Base
import ../../src/buffer.bend as Buffer
import ../../src/arena.bend as Arena
import ../../src/io.bend as Io
import ../../src/gfx_vk.bend as Gfx
import ./snapshot.bend as Snapshot

def particle_count() -> U32:
  100000

def graph_count() -> U32:
  64

@unsafe def init_graph(done: Bool, +index: U32, +graph: U32) -> IO(Unit):
  match done:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        Unit <- IO.try(Unit, Buffer.write_f32(graph, index, 0.0))
        init_graph(U32.is_eq(U32.add(index, 1), graph_count()), U32.add(index, 1), graph)

@unsafe def shift_graph(done: Bool, +index: U32, +graph: U32, +latest: F32) -> IO(Unit):
  match done:
    case True{}:
      IO.try(Unit, Buffer.write_f32(graph, 63, latest))
    case False{}:
      do IO<Unit>:
        next: F32 <- IO.try(F32, Buffer.read_f32(graph, U32.add(index, 1)))
        Unit <- IO.try(Unit, Buffer.write_f32(graph, index, next))
        shift_graph(U32.is_eq(U32.add(index, 1), 63), U32.add(index, 1), graph, latest)

def handle_key(is_down: Bool, key: U32, gfx: U32, buffer: U32) -> IO(Unit):
  match is_down:
    case True{}:
      match key:
        case 83:
          do IO<Unit>:
            bytes: U32 <- IO.try(U32, Snapshot.snapshot_save(gfx, buffer, "build/particles_100k.bin"))
            IO.print("GPU snapshot saved: " ++ U32.show(bytes) ++ " bytes (CRC32)")
        case 76:
          do IO<Unit>:
            bytes: U32 <- IO.try(U32, Snapshot.snapshot_load(gfx, buffer, "build/particles_100k.bin"))
            IO.print("GPU snapshot loaded: " ++ U32.show(bytes) ++ " bytes (CRC32 verified)")
        case _:
          IO.pure(Unit, Unit{})
    case False{}:
      IO.pure(Unit, Unit{})

@unsafe def scan_events(done: Bool, +index: U32, +total: U32, +window: U32, +gfx: U32, +buffer: U32) -> IO(Unit):
  match done:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        kind: U32 <- IO.try(U32, Io.event_type(window, index))
        key: U32 <- IO.try(U32, Io.event_key(window, index))
        Unit <- handle_key(U32.is_eq(kind, 1), key, gfx, buffer)
        scan_events(U32.is_eq(U32.add(index, 1), total), U32.add(index, 1), total, window, gfx, buffer)

@unsafe def run_loop(closed: Bool, +window: U32, +arena: U32, +gfx: U32, +shader: U32, +pipeline: U32, +gpu_buffer: U32, +gpu_instance_buffer: U32, +graph: U32) -> IO(Unit):
  match closed:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        Unit <- IO.try(Unit, Arena.reset(arena))
        +event_count: U32 <- IO.try(U32, Io.poll(window, arena))
        +should_close: U32 <- IO.try(U32, Io.should_close(window))
        +dt: F32 <- IO.try(F32, Io.delta_time(window))
        +frame_ms: F32 = F32.mul(dt, 1000.0)
        Unit <- shift_graph(False{}, 0, graph, frame_ms)
        Unit <- IO.try(Unit, Gfx.dispatch_compute(gfx, pipeline, 391, 1, 1))
        Unit <- IO.try(Unit, Gfx.begin_frame(gfx, 0.012, 0.018, 0.035, 1.0))
        Unit <- IO.try(Unit, Gfx.draw_instanced(gfx, shader, gpu_instance_buffer, particle_count()))
        Unit <- IO.try(Unit, Gfx.draw_rect(gfx, 16.0, 16.0, 340.0, 112.0, 2852126975))
        Unit <- IO.try(Unit, Gfx.draw_text(gfx, 26.0, 26.0, "100000 PARTICLES", 4294967295))
        Unit <- IO.try(Unit, Gfx.draw_text(gfx, 26.0, 44.0, "FPS " ++ F32.show(F32.div(1.0, dt)) ++ " MS " ++ F32.show(frame_ms), 4294967295))
        Unit <- IO.try(Unit, Gfx.draw_text(gfx, 26.0, 62.0, "S SAVE  L LOAD  CRC32", 4294967295))
        Unit <- IO.try(Unit, Gfx.draw_graph(gfx, 26.0, 82.0, 300.0, 34.0, graph, graph_count()))
        Unit <- IO.try(Unit, Gfx.end_frame(gfx))
        Unit <- scan_events(U32.is_eq(event_count, 0), 0, event_count, window, gfx, gpu_buffer)
        run_loop(U32.is_eq(should_close, 1), window, arena, gfx, shader, pipeline, gpu_buffer, gpu_instance_buffer, graph)

def main() -> IO(Unit):
  do IO<Unit>:
    +window: U32 <- IO.try(U32, Io.init_vk(1280, 720, 0))
    +arena: U32 <- IO.try(U32, Arena.create(65536))
    +gpu_buffer: U32 <- IO.try(U32, Buffer.create(Buffer.BufferMat4{}, particle_count()))
    +graph: U32 <- IO.try(U32, Buffer.create(Buffer.BufferF32{}, graph_count()))
    Unit <- init_graph(False{}, 0, graph)
    +gfx: U32 <- IO.try(U32, Gfx.init(window))
    +shader: U32 <- IO.try(U32, Gfx.create_shader(gfx, "build/gpu_compute_100k.vert.spv", "build/gpu_compute_100k.frag.spv"))
    zeroed: U32 <- IO.try(U32, Snapshot.buffer_zero(gpu_buffer))
    +gpu_instance_buffer: U32 <- IO.try(U32, Gfx.bind_instance_buffer(gfx, gpu_buffer, 64))
    +pipeline: U32 <- IO.try(U32, Gfx.create_compute_pipeline(gfx, "build/gpu_compute_100k.comp.spv"))
    Unit <- IO.try(Unit, Gfx.bind_compute_buffer(gfx, pipeline, 0, gpu_buffer))
    IO.print("bend-mem GPU Compute 100k: 100000 storage-buffer particles; S saves and L loads a CRC32 binary snapshot")
    Unit <- run_loop(False{}, window, arena, gfx, shader, pipeline, gpu_buffer, gpu_instance_buffer, graph)
    Unit <- IO.try(Unit, Gfx.shutdown(gfx))
    Unit <- IO.try(Unit, Io.shutdown(window))
    Unit <- IO.try(Unit, Buffer.destroy(gpu_buffer))
    Unit <- IO.try(Unit, Buffer.destroy(graph))
    Unit <- IO.try(Unit, Arena.destroy(arena))
    IO.pure(Unit, Unit{})
