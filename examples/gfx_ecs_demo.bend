import Base
import ../src/ecs.bend as Ecs
import ../src/buffer.bend as Buffer
import ../src/arena.bend as Arena
import ../src/io.bend as Io
import ../src/gfx.bend as Gfx

def component_position() -> U32:
  0

def component_velocity() -> U32:
  1

def component_color() -> U32:
  2

@unsafe def finish_seed(done: Bool, +i: U32, +count: U32, +world: U32, +buffer_offset: U32, +positions: U32, +velocities: U32, +colors: U32, +instances: U32) -> IO(Unit):
  match done:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        +entity: U32 <- IO.try(U32, Ecs.spawn(world))
        slot_pos: U32 <- IO.try(U32, Ecs.attach(world, entity, component_position()))
        +slot_vel: U32 <- IO.try(U32, Ecs.attach(world, entity, component_velocity()))
        slot_color: U32 <- IO.try(U32, Ecs.attach(world, entity, component_color()))
        +buffer_slot: U32 = U32.add(buffer_offset, slot_pos)
        Unit <- IO.try(Unit, Buffer.write_vec3_component(positions, buffer_slot, 0, 0.0))
        Unit <- IO.try(Unit, Buffer.write_vec3_component(positions, buffer_slot, 1, 0.0))
        Unit <- IO.try(Unit, Buffer.write_vec3_component(positions, buffer_slot, 2, 0.0))
        Unit <- IO.try(Unit, Buffer.write_vec3_component(velocities, U32.add(buffer_offset, slot_vel), 0, 0.0005))
        Unit <- IO.try(Unit, Buffer.write_vec3_component(velocities, U32.add(buffer_offset, slot_vel), 1, 0.0003))
        Unit <- IO.try(Unit, Buffer.write_vec3_component(velocities, U32.add(buffer_offset, slot_vel), 2, 0.0))
        Unit <- IO.try(Unit, Buffer.write_f32(colors, U32.add(buffer_offset, slot_color), 0.65))
        Unit <- IO.try(Unit, Buffer.write_mat4_component(instances, buffer_slot, 0, 0.0))
        Unit <- IO.try(Unit, Buffer.write_mat4_component(instances, buffer_slot, 1, 0.0))
        Unit <- IO.try(Unit, Buffer.write_mat4_component(instances, buffer_slot, 2, 0.0))
        Unit <- IO.try(Unit, Buffer.write_mat4_component(instances, buffer_slot, 3, 0.65))
        finish_seed(U32.is_eq(U32.add(i, 1), count), U32.add(i, 1), count, world, buffer_offset, positions, velocities, colors, instances)

@unsafe def update_instances(done: Bool, +cursor: U32, +count: U32, +buffer_offset: U32, +world: U32, +positions: U32, +velocities: U32, +colors: U32, +instances: U32) -> IO(Unit):
  match done:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        +slot: U32 <- IO.try(U32, Ecs.query_next(world, cursor, 7, 0, 0, 0))
        +buffer_slot: U32 = U32.add(buffer_offset, slot)
        px: F32 <- IO.try(F32, Buffer.read_vec3_component(positions, buffer_slot, 0))
        py: F32 <- IO.try(F32, Buffer.read_vec3_component(positions, buffer_slot, 1))
        pz: F32 <- IO.try(F32, Buffer.read_vec3_component(positions, buffer_slot, 2))
        color: F32 <- IO.try(F32, Buffer.read_f32(colors, buffer_slot))
        vx: F32 <- IO.try(F32, Buffer.read_vec3_component(velocities, buffer_slot, 0))
        vy: F32 <- IO.try(F32, Buffer.read_vec3_component(velocities, buffer_slot, 1))
        +nx: F32 = F32.add(px, vx)
        +ny: F32 = F32.add(py, vy)
        Unit <- IO.try(Unit, Buffer.write_vec3_component(positions, buffer_slot, 0, nx))
        Unit <- IO.try(Unit, Buffer.write_vec3_component(positions, buffer_slot, 1, ny))
        Unit <- IO.try(Unit, Buffer.write_mat4_component(instances, buffer_slot, 0, nx))
        Unit <- IO.try(Unit, Buffer.write_mat4_component(instances, buffer_slot, 1, ny))
        Unit <- IO.try(Unit, Buffer.write_mat4_component(instances, buffer_slot, 2, pz))
        Unit <- IO.try(Unit, Buffer.write_mat4_component(instances, buffer_slot, 3, color))
        +next: U32 = U32.add(slot, 1)
        update_instances(U32.is_eq(next, count), next, count, buffer_offset, world, positions, velocities, colors, instances)

def handle_event(is_r: Bool, +world0: U32, +world1: U32, +world2: U32, +world3: U32, +world4: U32, snapshot0: U32, snapshot1: U32, snapshot2: U32, snapshot3: U32, snapshot4: U32) -> IO(Unit):
  match is_r:
    case True{}:
      do IO<Unit>:
        Unit <- IO.try(Unit, Ecs.world_restore(world0, snapshot0))
        Unit <- IO.try(Unit, Ecs.world_restore(world1, snapshot1))
        Unit <- IO.try(Unit, Ecs.world_restore(world2, snapshot2))
        Unit <- IO.try(Unit, Ecs.world_restore(world3, snapshot3))
        Unit <- IO.try(Unit, Ecs.world_restore(world4, snapshot4))
        IO.print("all five ECS world snapshots restored")
    case False{}:
      IO.pure(Unit, Unit{})

def handle_key_event(is_key_down: Bool, is_restore_key: Bool, +world0: U32, +world1: U32, +world2: U32, +world3: U32, +world4: U32, snapshot0: U32, snapshot1: U32, snapshot2: U32, snapshot3: U32, snapshot4: U32) -> IO(Unit):
  match is_key_down:
    case True{}:
      handle_event(is_restore_key, world0, world1, world2, world3, world4, snapshot0, snapshot1, snapshot2, snapshot3, snapshot4)
    case False{}:
      IO.pure(Unit, Unit{})

@unsafe def scan_events(done: Bool, +index: U32, +total: U32, +window: U32, +world0: U32, +world1: U32, +world2: U32, +world3: U32, +world4: U32, +snapshot0: U32, +snapshot1: U32, +snapshot2: U32, +snapshot3: U32, +snapshot4: U32) -> IO(Unit):
  match done:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        kind: U32 <- IO.try(U32, Io.event_type(window, index))
        key: U32 <- IO.try(U32, Io.event_key(window, index))
        is_key_down: Bool = U32.is_eq(kind, 1)
        is_restore_key: Bool = U32.is_eq(key, 82)
        Unit <- handle_key_event(is_key_down, is_restore_key, world0, world1, world2, world3, world4, snapshot0, snapshot1, snapshot2, snapshot3, snapshot4)
        scan_events(U32.is_eq(U32.add(index, 1), total), U32.add(index, 1), total, window, world0, world1, world2, world3, world4, snapshot0, snapshot1, snapshot2, snapshot3, snapshot4)

@unsafe def run_loop(closed: Bool, +window: U32, +arena: U32, +gfx: U32, +shader: U32, +gpu_buffer: U32, +world0: U32, +world1: U32, +world2: U32, +world3: U32, +world4: U32, +snapshot0: U32, +snapshot1: U32, +snapshot2: U32, +snapshot3: U32, +snapshot4: U32, +positions: U32, +velocities: U32, +colors: U32, +instances: U32) -> IO(Unit):
  match closed:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        Unit <- IO.try(Unit, Arena.reset(arena))
        +event_count: U32 <- IO.try(U32, Io.poll(window, arena))
        +should_close: U32 <- IO.try(U32, Io.should_close(window))
        Unit <- update_instances(False{}, 0, 2047, 0, world0, positions, velocities, colors, instances)
        Unit <- update_instances(False{}, 0, 2047, 2048, world1, positions, velocities, colors, instances)
        Unit <- update_instances(False{}, 0, 2047, 4096, world2, positions, velocities, colors, instances)
        Unit <- update_instances(False{}, 0, 2047, 6144, world3, positions, velocities, colors, instances)
        Unit <- update_instances(False{}, 0, 2047, 8192, world4, positions, velocities, colors, instances)
        Unit <- IO.try(Unit, Gfx.begin_frame(gfx, 0.025, 0.035, 0.06, 1.0))
        Unit <- IO.try(Unit, Gfx.draw_instanced(gfx, shader, gpu_buffer, 10235))
        Unit <- IO.try(Unit, Gfx.draw_rect(gfx, 16.0, 16.0, 260.0, 44.0, 270026956))
        Unit <- IO.try(Unit, Gfx.draw_text(gfx, 24.0, 28.0, "ECS 10235", 3874635775))
        Unit <- IO.try(Unit, Gfx.end_frame(gfx))
        Unit <- scan_events(U32.is_eq(event_count, 0), 0, event_count, window, world0, world1, world2, world3, world4, snapshot0, snapshot1, snapshot2, snapshot3, snapshot4)
        run_loop(U32.is_eq(should_close, 1), window, arena, gfx, shader, gpu_buffer, world0, world1, world2, world3, world4, snapshot0, snapshot1, snapshot2, snapshot3, snapshot4, positions, velocities, colors, instances)

def main() -> IO(Unit):
  do IO<Unit>:
    +world0: U32 <- IO.try(U32, Ecs.create_world())
    +world1: U32 <- IO.try(U32, Ecs.create_world())
    +world2: U32 <- IO.try(U32, Ecs.create_world())
    +world3: U32 <- IO.try(U32, Ecs.create_world())
    +world4: U32 <- IO.try(U32, Ecs.create_world())
    +positions: U32 <- IO.try(U32, Buffer.create(Buffer.BufferVec3{}, 10240))
    +velocities: U32 <- IO.try(U32, Buffer.create(Buffer.BufferVec3{}, 10240))
    +colors: U32 <- IO.try(U32, Buffer.create(Buffer.BufferF32{}, 10240))
    +instances: U32 <- IO.try(U32, Buffer.create(Buffer.BufferMat4{}, 10240))
    Unit <- finish_seed(False{}, 0, 2047, world0, 0, positions, velocities, colors, instances)
    Unit <- finish_seed(False{}, 0, 2047, world1, 2048, positions, velocities, colors, instances)
    Unit <- finish_seed(False{}, 0, 2047, world2, 4096, positions, velocities, colors, instances)
    Unit <- finish_seed(False{}, 0, 2047, world3, 6144, positions, velocities, colors, instances)
    Unit <- finish_seed(False{}, 0, 2047, world4, 8192, positions, velocities, colors, instances)
    +snapshot0: U32 <- IO.try(U32, Ecs.world_snapshot(world0))
    +snapshot1: U32 <- IO.try(U32, Ecs.world_snapshot(world1))
    +snapshot2: U32 <- IO.try(U32, Ecs.world_snapshot(world2))
    +snapshot3: U32 <- IO.try(U32, Ecs.world_snapshot(world3))
    +snapshot4: U32 <- IO.try(U32, Ecs.world_snapshot(world4))
    +transient0: U32 <- IO.try(U32, Ecs.spawn(world0))
    +transient1: U32 <- IO.try(U32, Ecs.spawn(world1))
    +transient2: U32 <- IO.try(U32, Ecs.spawn(world2))
    +transient3: U32 <- IO.try(U32, Ecs.spawn(world3))
    +transient4: U32 <- IO.try(U32, Ecs.spawn(world4))
    transient_slot0: U32 <- IO.try(U32, Ecs.attach(world0, transient0, 3))
    transient_slot1: U32 <- IO.try(U32, Ecs.attach(world1, transient1, 3))
    transient_slot2: U32 <- IO.try(U32, Ecs.attach(world2, transient2, 3))
    transient_slot3: U32 <- IO.try(U32, Ecs.attach(world3, transient3, 3))
    transient_slot4: U32 <- IO.try(U32, Ecs.attach(world4, transient4, 3))
    IO.print("five worlds seeded; transient slots " ++ U32.show(transient_slot0) ++ "," ++ U32.show(transient_slot1) ++ "," ++ U32.show(transient_slot2) ++ "," ++ U32.show(transient_slot3) ++ "," ++ U32.show(transient_slot4))
    +window: U32 <- IO.try(U32, Io.init(1280, 720, 0))
    +arena: U32 <- IO.try(U32, Arena.create(1048576))
    +gfx: U32 <- IO.try(U32, Gfx.init(window))
    +shader: U32 <- IO.try(U32, Gfx.create_shader(gfx, "examples/gfx_ecs.vert", "examples/gfx_ecs.frag"))
    +gpu_buffer: U32 <- IO.try(U32, Gfx.bind_instance_buffer(gfx, instances, 64))
    IO.print("bend-SDK ECS demo: 10235 renderable ECS entities + 5 rewind markers; 10235 GPU instances; press R to restore five snapshots")
    Unit <- run_loop(False{}, window, arena, gfx, shader, gpu_buffer, world0, world1, world2, world3, world4, snapshot0, snapshot1, snapshot2, snapshot3, snapshot4, positions, velocities, colors, instances)
    Unit <- IO.try(Unit, Gfx.shutdown(gfx))
    Unit <- IO.try(Unit, Io.shutdown(window))
    Unit <- IO.try(Unit, Ecs.snapshot_destroy(snapshot0))
    Unit <- IO.try(Unit, Ecs.snapshot_destroy(snapshot1))
    Unit <- IO.try(Unit, Ecs.snapshot_destroy(snapshot2))
    Unit <- IO.try(Unit, Ecs.snapshot_destroy(snapshot3))
    Unit <- IO.try(Unit, Ecs.snapshot_destroy(snapshot4))
    Unit <- IO.try(Unit, Ecs.destroy_world(world0))
    Unit <- IO.try(Unit, Ecs.destroy_world(world1))
    Unit <- IO.try(Unit, Ecs.destroy_world(world2))
    Unit <- IO.try(Unit, Ecs.destroy_world(world3))
    Unit <- IO.try(Unit, Ecs.destroy_world(world4))
    Unit <- IO.try(Unit, Buffer.destroy(positions))
    Unit <- IO.try(Unit, Buffer.destroy(velocities))
    Unit <- IO.try(Unit, Buffer.destroy(colors))
    Unit <- IO.try(Unit, Buffer.destroy(instances))
    Unit <- IO.try(Unit, Arena.destroy(arena))
    IO.pure(Unit, Unit{})
