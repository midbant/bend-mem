import Base
import ../../src/buffer.bend as Buffer
import ../../src/arena.bend as Arena
import ../../src/io.bend as Io
import ../../src/gfx_vk.bend as Gfx
import ../../src/particles.bend as Particles

@unsafe def init_graph(done: Bool, +index: U32, +graph: U32) -> IO(Unit):
  match done:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        Unit <- IO.try(Unit, Buffer.write_f32(graph, index, 0.0))
        init_graph(U32.is_eq(U32.add(index, 1), 64), U32.add(index, 1), graph)

@unsafe def shift_graph(done: Bool, +index: U32, +graph: U32, +latest: F32) -> IO(Unit):
  match done:
    case True{}:
      IO.try(Unit, Buffer.write_f32(graph, 63, latest))
    case False{}:
      do IO<Unit>:
        next: F32 <- IO.try(F32, Buffer.read_f32(graph, U32.add(index, 1)))
        Unit <- IO.try(Unit, Buffer.write_f32(graph, index, next))
        shift_graph(U32.is_eq(U32.add(index, 1), 63), U32.add(index, 1), graph, latest)

@unsafe def run_loop(closed: Bool, +window: U32, +arena: U32, +gfx: U32, +step: U32, +points: U32, +particles: U32, +graph: U32, +yaw: F32) -> IO(Unit):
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
        +next_yaw: F32 = F32.add(yaw, F32.mul(dt, 0.4))
        Unit <- shift_graph(False{}, 0, graph, frame_ms)
        Unit <- IO.try(Unit, Gfx.dispatch_compute(gfx, step, Particles.workgroups(), 1, 1))
        Unit <- IO.try(Unit, Gfx.begin_frame(gfx, 0.012, 0.018, 0.035, 1.0))
        Unit <- IO.try(Unit, Gfx.set_orbit_camera(gfx, yaw, 0.35, 3.5))
        Unit <- IO.try(Unit, Gfx.draw_rect(gfx, 16.0, 16.0, 420.0, 112.0, 2852126975))
        Unit <- IO.try(Unit, Gfx.draw_points(gfx, points, particles, Particles.particle_count()))
        Unit <- IO.try(Unit, Gfx.draw_text(gfx, 26.0, 26.0, "1000000 PARTICLES UVEC2 8 BYTES 3D", 4294967295))
        Unit <- IO.try(Unit, Gfx.draw_text(gfx, 26.0, 44.0, "MS " ++ F32.show(frame_ms), 4294967295))
        Unit <- IO.try(Unit, Gfx.draw_graph(gfx, 26.0, 70.0, 300.0, 34.0, graph, 64))
        Unit <- IO.try(Unit, Gfx.end_frame(gfx))
        run_loop(U32.is_eq(should_close, 1), window, arena, gfx, step, points, particles, graph, next_yaw)

def main() -> IO(Unit):
  do IO<Unit>:
    +window: U32 <- IO.try(U32, Io.init_vk(1280, 720, 0))
    +arena: U32 <- IO.try(U32, Arena.create(65536))
    +particles: U32 <- IO.try(U32, Buffer.create(Buffer.BufferUVec2{}, Particles.particle_count()))
    +graph: U32 <- IO.try(U32, Buffer.create(Buffer.BufferF32{}, 64))
    Unit <- init_graph(False{}, 0, graph)
    +gfx: U32 <- IO.try(U32, Gfx.init(window))
    +shared: U32 <- IO.try(U32, Gfx.bind_instance_buffer(gfx, particles, Particles.particle_stride_bytes()))
    +points: U32 <- IO.try(U32, Gfx.create_points_pipeline(gfx, "build/gpu_1m_points.vert.spv", "build/gpu_1m_points.frag.spv"))
    +init_pipeline: U32 <- IO.try(U32, Gfx.create_compute_pipeline(gfx, "build/gpu_1m_init.comp.spv"))
    +step_pipeline: U32 <- IO.try(U32, Gfx.create_compute_pipeline(gfx, "build/gpu_1m_step.comp.spv"))
    Unit <- IO.try(Unit, Gfx.bind_compute_buffer(gfx, init_pipeline, 0, particles))
    Unit <- IO.try(Unit, Gfx.bind_compute_buffer(gfx, step_pipeline, 0, particles))
    Unit <- IO.try(Unit, Gfx.dispatch_compute(gfx, init_pipeline, Particles.workgroups(), 1, 1))
    IO.print("bend-SDK GPU Compute 1M: " ++ U32.show(Particles.particle_count()) ++ " uvec2 particles, " ++ U32.show(Particles.particle_stride_bytes()) ++ " bytes each")
    Unit <- run_loop(False{}, window, arena, gfx, step_pipeline, points, particles, graph, 0.0)
    Unit <- IO.try(Unit, Gfx.shutdown(gfx))
    Unit <- IO.try(Unit, Io.shutdown(window))
    Unit <- IO.try(Unit, Buffer.destroy(graph))
    Unit <- IO.try(Unit, Buffer.destroy(particles))
    Unit <- IO.try(Unit, Arena.destroy(arena))
    IO.pure(Unit, Unit{})
