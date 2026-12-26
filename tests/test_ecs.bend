import Base
import ../src/ecs.bend as Ecs
import ../src/buffer.bend as Buffer

def check_equal_result(equal: Bool) -> IO(Unit):
  match equal:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      IO.die(Unit, 1, "ECS value mismatch")

def check_equal(actual: U32, expected: U32) -> IO(Unit):
  check_equal_result(U32.is_eq(actual, expected))

def expect_failure_u32(result: Result<&1, &1, U32 & String, U32>, expected: U32) -> IO(Unit):
  match result:
    case Fail{error}:
      match error:
        case Tuple{code, _}:
          check_equal(code, expected)
    case Done{value}:
      IO.die(Unit, 1, "expected ECS operation to fail")

def expect_failure_unit(result: Result<&1, &1, U32 & String, Unit>, expected: U32) -> IO(Unit):
  match result:
    case Fail{error}:
      match error:
        case Tuple{code, _}:
          check_equal(code, expected)
    case Done{value}:
      IO.die(Unit, 1, "expected ECS operation to fail")

def check_equal_f32_result(equal: Bool) -> IO(Unit):
  match equal:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      IO.die(Unit, 1, "ECS integration float mismatch")

def check_equal_f32(actual: F32, expected: F32) -> IO(Unit):
  check_equal_f32_result(F32.is_eq(actual, expected))

def check_not_equal_result(equal: Bool) -> IO(Unit):
  match equal:
    case False{}:
      IO.pure(Unit, Unit{})
    case True{}:
      IO.die(Unit, 1, "ECS handle did not change")

def check_not_equal(actual: U32, expected: U32) -> IO(Unit):
  check_not_equal_result(U32.is_eq(actual, expected))

@unsafe def spawn_many_step(+world: U32, +count: U32, done: Bool) -> IO(Unit):
  match done:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        entity : U32 <- IO.try(U32, Ecs.spawn(world))
        Unit <- check_not_equal(entity, 0)
        Unit <- spawn_many_step(world, U32.sub(count, 1), U32.is_eq(U32.sub(count, 1), 0))
        IO.pure(Unit, Unit{})

@unsafe def check_component_ids_step(+world: U32, +entity: U32, +comp_id: U32, done: Bool) -> IO(Unit):
  match done:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        +slot_index : U32 <- IO.try(U32, Ecs.slot(world, entity))
        attached : U32 <- IO.try(U32, Ecs.attach(world, entity, U32.sub(comp_id, 1)))
        Unit <- check_equal(attached, slot_index)
        present : U32 <- IO.try(U32, Ecs.has(world, entity, U32.sub(comp_id, 1)))
        Unit <- check_equal(present, 1)
        duplicate : U32 <- IO.try(U32, Ecs.attach(world, entity, U32.sub(comp_id, 1)))
        Unit <- check_equal(duplicate, slot_index)
        Unit <- IO.try(Unit, Ecs.detach(world, entity, U32.sub(comp_id, 1)))
        absent : U32 <- IO.try(U32, Ecs.has(world, entity, U32.sub(comp_id, 1)))
        Unit <- check_equal(absent, 0)
        Unit <- check_component_ids_step(world, entity, U32.sub(comp_id, 1), U32.is_eq(U32.sub(comp_id, 1), 0))
        IO.pure(Unit, Unit{})

def attach_check(+world: U32, +entity: U32, comp_id: U32) -> IO(Unit):
  do IO<Unit>:
    slot_index : U32 <- IO.try(U32, Ecs.slot(world, entity))
    attached : U32 <- IO.try(U32, Ecs.attach(world, entity, comp_id))
    Unit <- check_equal(attached, slot_index)
    IO.pure(Unit, Unit{})

def main() -> IO(Unit):
  do IO<Unit>:
    +world : U32 <- IO.try(U32, Ecs.create_world())
    +pos_buf : U32 <- IO.try(U32, Buffer.create(Buffer.BufferF32{}, 4))
    +vel_buf : U32 <- IO.try(U32, Buffer.create(Buffer.BufferF32{}, 4))
    Unit <- IO.try(Unit, Buffer.write_f32(pos_buf, 0, 1.0))
    Unit <- IO.try(Unit, Buffer.write_f32(pos_buf, 1, 10.0))
    Unit <- IO.try(Unit, Buffer.write_f32(pos_buf, 2, -2.0))
    Unit <- IO.try(Unit, Buffer.write_f32(pos_buf, 3, 0.25))
    Unit <- IO.try(Unit, Buffer.write_f32(vel_buf, 0, 2.0))
    Unit <- IO.try(Unit, Buffer.write_f32(vel_buf, 1, -4.0))
    Unit <- IO.try(Unit, Buffer.write_f32(vel_buf, 2, 8.0))
    Unit <- IO.try(Unit, Buffer.write_f32(vel_buf, 3, 0.5))
    integrated : U32 <- IO.try(U32, Ecs.batch_integrate(world, pos_buf, vel_buf, 4, 0.5))
    Unit <- check_equal(integrated, 4)
    p0 : F32 <- IO.try(F32, Buffer.read_f32(pos_buf, 0))
    p1 : F32 <- IO.try(F32, Buffer.read_f32(pos_buf, 1))
    p2 : F32 <- IO.try(F32, Buffer.read_f32(pos_buf, 2))
    p3 : F32 <- IO.try(F32, Buffer.read_f32(pos_buf, 3))
    Unit <- check_equal_f32(p0, 2.0)
    Unit <- check_equal_f32(p1, 8.0)
    Unit <- check_equal_f32(p2, 2.0)
    Unit <- check_equal_f32(p3, 0.5)
    short_buffer : Result<&1, &1, U32 & String, U32> <- Ecs.batch_integrate(world, pos_buf, vel_buf, 5, 0.5)
    Unit <- expect_failure_u32(short_buffer, 22)
    Unit <- IO.try(Unit, Buffer.destroy(pos_buf))
    Unit <- IO.try(Unit, Buffer.destroy(vel_buf))
    +first : U32 <- IO.try(U32, Ecs.spawn(world))
    +second : U32 <- IO.try(U32, Ecs.spawn(world))
    Unit <- check_not_equal(first, 0)
    Unit <- check_not_equal(second, 0)
    +first_slot : U32 <- IO.try(U32, Ecs.slot(world, first))
    +second_slot : U32 <- IO.try(U32, Ecs.slot(world, second))
    Unit <- check_not_equal(first_slot, second_slot)

    Unit <- check_component_ids_step(world, first, 64, False{})
    Unit <- attach_check(world, first, 63)
    high_present : U32 <- IO.try(U32, Ecs.has(world, first, 63))
    Unit <- check_equal(high_present, 1)
    bad_attach : Result<&1, &1, U32 & String, U32> <- Ecs.attach(world, first, 64)
    Unit <- expect_failure_u32(bad_attach, 22)
    bad_detach : Result<&1, &1, U32 & String, Unit> <- Ecs.detach(world, first, 64)
    Unit <- expect_failure_unit(bad_detach, 22)
    bad_has : Result<&1, &1, U32 & String, U32> <- Ecs.has(world, first, 64)
    Unit <- expect_failure_u32(bad_has, 22)

    Unit <- attach_check(world, first, 32)
    Unit <- attach_check(world, second, 32)
    Unit <- attach_check(world, second, 5)
    query_required_hi : U32 <- IO.try(U32, Ecs.query_next(world, 0, 0, 1, 0, 0))
    Unit <- check_equal(query_required_hi, first_slot)
    query_excluded_hi : U32 <- IO.try(U32, Ecs.query_next(world, 0, 0, 1, 0, 2147483648))
    Unit <- check_equal(query_excluded_hi, second_slot)
    query_none : U32 <- IO.try(U32, Ecs.query_next(world, 0, 0, 0, 0, 0))
    Unit <- check_equal(query_none, first_slot)
    query_end : U32 <- IO.try(U32, Ecs.query_next(world, 2048, 0, 0, 0, 0))
    Unit <- check_equal(query_end, 4294967295)
    query_missing : U32 <- IO.try(U32, Ecs.query_next(world, 100, 0, 0, 0, 0))
    Unit <- check_equal(query_missing, 4294967295)

    Unit <- IO.try(Unit, Ecs.despawn(world, first))
    pending_alive : U32 <- IO.try(U32, Ecs.is_alive(world, first))
    Unit <- check_equal(pending_alive, 0)
    retired_query : U32 <- IO.try(U32, Ecs.query_next(world, first_slot, 0, 0, 0, 0))
    Unit <- check_equal(retired_query, second_slot)
    pending_spawn : U32 <- IO.try(U32, Ecs.spawn(world))
    pending_slot : U32 <- IO.try(U32, Ecs.slot(world, pending_spawn))
    Unit <- check_not_equal(pending_slot, first_slot)
    double_despawn : Result<&1, &1, U32 & String, Unit> <- Ecs.despawn(world, first)
    Unit <- expect_failure_unit(double_despawn, 22)
    Unit <- IO.try(Unit, Ecs.flush_world(world))
    stale_slot : Result<&1, &1, U32 & String, U32> <- Ecs.slot(world, first)
    Unit <- expect_failure_u32(stale_slot, 22)
    stale_attach : Result<&1, &1, U32 & String, U32> <- Ecs.attach(world, first, 1)
    Unit <- expect_failure_u32(stale_attach, 22)
    stale_alive : Result<&1, &1, U32 & String, U32> <- Ecs.is_alive(world, first)
    Unit <- expect_failure_u32(stale_alive, 22)
    +replacement : U32 <- IO.try(U32, Ecs.spawn(world))
    replacement_slot : U32 <- IO.try(U32, Ecs.slot(world, replacement))
    Unit <- check_equal(replacement_slot, first_slot)
    Unit <- check_not_equal(replacement, first)

    bad_world : Result<&1, &1, U32 & String, U32> <- Ecs.spawn(0)
    Unit <- expect_failure_u32(bad_world, 22)
    bad_entity : Result<&1, &1, U32 & String, U32> <- Ecs.is_alive(world, 0)
    Unit <- expect_failure_u32(bad_entity, 22)
    +pending_entity : U32 <- IO.try(U32, Ecs.spawn(world))
    Unit <- IO.try(Unit, Ecs.despawn(world, pending_entity))
    +snapshot : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    Unit <- check_not_equal(snapshot, 0)
    +snapshot_slot : U32 <- IO.try(U32, Ecs.slot(world, replacement))
    +attached_slot : U32 <- IO.try(U32, Ecs.attach(world, replacement, 12))
    Unit <- check_equal(attached_slot, snapshot_slot)
    +post_snapshot : U32 <- IO.try(U32, Ecs.spawn(world))
    Unit <- IO.try(Unit, Ecs.despawn(world, second))
    Unit <- IO.try(Unit, Ecs.flush_world(world))
    Unit <- IO.try(Unit, Ecs.world_restore(world, snapshot))
    restored_replacement_slot : U32 <- IO.try(U32, Ecs.slot(world, replacement))
    Unit <- check_equal(restored_replacement_slot, snapshot_slot)
    restored_replacement_component : U32 <- IO.try(U32, Ecs.has(world, replacement, 12))
    Unit <- check_equal(restored_replacement_component, 0)
    restored_second_alive : U32 <- IO.try(U32, Ecs.is_alive(world, second))
    Unit <- check_equal(restored_second_alive, 1)
    restored_pending_alive : U32 <- IO.try(U32, Ecs.is_alive(world, pending_entity))
    Unit <- check_equal(restored_pending_alive, 0)
    post_snapshot_alive : Result<&1, &1, U32 & String, U32> <- Ecs.is_alive(world, post_snapshot)
    Unit <- expect_failure_u32(post_snapshot_alive, 22)
    post_snapshot_slot : Result<&1, &1, U32 & String, U32> <- Ecs.slot(world, post_snapshot)
    Unit <- expect_failure_u32(post_snapshot_slot, 22)
    post_snapshot_attach : Result<&1, &1, U32 & String, U32> <- Ecs.attach(world, post_snapshot, 3)
    Unit <- expect_failure_u32(post_snapshot_attach, 22)
    Unit <- IO.try(Unit, Ecs.world_restore(world, snapshot))
    restored_query : U32 <- IO.try(U32, Ecs.query_next(world, 0, 0, 0, 0, 0))
    Unit <- check_equal(restored_query, first_slot)
    +other_world : U32 <- IO.try(U32, Ecs.create_world())
    wrong_world_restore : Result<&1, &1, U32 & String, Unit> <- Ecs.world_restore(other_world, snapshot)
    Unit <- expect_failure_unit(wrong_world_restore, 22)
    bad_snapshot : Result<&1, &1, U32 & String, Unit> <- Ecs.world_restore(world, 0)
    Unit <- expect_failure_unit(bad_snapshot, 22)
    Unit <- IO.try(Unit, Ecs.snapshot_destroy(snapshot))
    double_snapshot_destroy : Result<&1, &1, U32 & String, Unit> <- Ecs.snapshot_destroy(snapshot)
    Unit <- expect_failure_unit(double_snapshot_destroy, 22)
    +other_snapshot : U32 <- IO.try(U32, Ecs.world_snapshot(other_world))
    Unit <- check_not_equal(other_snapshot, 0)
    Unit <- IO.try(Unit, Ecs.destroy_world(other_world))
    +recreated_world : U32 <- IO.try(U32, Ecs.create_world())
    recreated_restore : Result<&1, &1, U32 & String, Unit> <- Ecs.world_restore(recreated_world, other_snapshot)
    Unit <- expect_failure_unit(recreated_restore, 22)
    Unit <- IO.try(Unit, Ecs.snapshot_destroy(other_snapshot))
    Unit <- IO.try(Unit, Ecs.destroy_world(recreated_world))
    +snap0 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap1 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap2 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap3 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap4 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap5 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap6 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap7 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap8 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap9 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap10 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap11 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap12 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap13 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap14 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    +snap15 : U32 <- IO.try(U32, Ecs.world_snapshot(world))
    snapshot_overflow : Result<&1, &1, U32 & String, U32> <- Ecs.world_snapshot(world)
    Unit <- expect_failure_u32(snapshot_overflow, 28)
    Unit <- IO.try(Unit, Ecs.destroy_world(world))
    double_destroy : Result<&1, &1, U32 & String, Unit> <- Ecs.destroy_world(world)
    Unit <- expect_failure_unit(double_destroy, 22)

    +capacity_world : U32 <- IO.try(U32, Ecs.create_world())
    Unit <- spawn_many_step(capacity_world, 2048, False{})
    entity_overflow : Result<&1, &1, U32 & String, U32> <- Ecs.spawn(capacity_world)
    Unit <- expect_failure_u32(entity_overflow, 28)
    Unit <- IO.try(Unit, Ecs.destroy_world(capacity_world))

    +w0 : U32 <- IO.try(U32, Ecs.create_world())
    +w1 : U32 <- IO.try(U32, Ecs.create_world())
    +w2 : U32 <- IO.try(U32, Ecs.create_world())
    +w3 : U32 <- IO.try(U32, Ecs.create_world())
    +w4 : U32 <- IO.try(U32, Ecs.create_world())
    +w5 : U32 <- IO.try(U32, Ecs.create_world())
    +w6 : U32 <- IO.try(U32, Ecs.create_world())
    +w7 : U32 <- IO.try(U32, Ecs.create_world())
    +w8 : U32 <- IO.try(U32, Ecs.create_world())
    +w9 : U32 <- IO.try(U32, Ecs.create_world())
    +w10 : U32 <- IO.try(U32, Ecs.create_world())
    +w11 : U32 <- IO.try(U32, Ecs.create_world())
    +w12 : U32 <- IO.try(U32, Ecs.create_world())
    +w13 : U32 <- IO.try(U32, Ecs.create_world())
    +w14 : U32 <- IO.try(U32, Ecs.create_world())
    +w15 : U32 <- IO.try(U32, Ecs.create_world())
    world_overflow : Result<&1, &1, U32 & String, U32> <- Ecs.create_world()
    Unit <- expect_failure_u32(world_overflow, 28)
    Unit <- IO.try(Unit, Ecs.destroy_world(w0))
    +reused_world : U32 <- IO.try(U32, Ecs.create_world())
    Unit <- check_not_equal(reused_world, w0)
    Unit <- IO.try(Unit, Ecs.destroy_world(reused_world))
    Unit <- IO.try(Unit, Ecs.destroy_world(w1))
    Unit <- IO.try(Unit, Ecs.destroy_world(w2))
    Unit <- IO.try(Unit, Ecs.destroy_world(w3))
    Unit <- IO.try(Unit, Ecs.destroy_world(w4))
    Unit <- IO.try(Unit, Ecs.destroy_world(w5))
    Unit <- IO.try(Unit, Ecs.destroy_world(w6))
    Unit <- IO.try(Unit, Ecs.destroy_world(w7))
    Unit <- IO.try(Unit, Ecs.destroy_world(w8))
    Unit <- IO.try(Unit, Ecs.destroy_world(w9))
    Unit <- IO.try(Unit, Ecs.destroy_world(w10))
    Unit <- IO.try(Unit, Ecs.destroy_world(w11))
    Unit <- IO.try(Unit, Ecs.destroy_world(w12))
    Unit <- IO.try(Unit, Ecs.destroy_world(w13))
    Unit <- IO.try(Unit, Ecs.destroy_world(w14))
    Unit <- IO.try(Unit, Ecs.destroy_world(w15))
    IO.pure(Unit, Unit{})
