import Base
import ../src/arena.bend as Arena
import ../src/buffer.bend as Buffer
import ../src/io_ring.bend as Io

def expect_failure_u32(result: Result<&1, &1, U32 & String, U32>) -> IO(Unit):
  match result:
    case Fail{error}:
      IO.pure(Unit, Unit{})
    case Done{value}:
      IO.die(Unit, 1, "expected ring operation to fail")

def expect_failure_unit(result: Result<&1, &1, U32 & String, Unit>) -> IO(Unit):
  match result:
    case Fail{error}:
      IO.pure(Unit, Unit{})
    case Done{value}:
      IO.die(Unit, 1, "expected ring operation to fail")

def expect_bool(value: Bool) -> IO(Unit):
  match value:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      IO.die(Unit, 1, "ring value mismatch")

def check_equal(actual: U32, expected: U32) -> IO(Unit):
  expect_bool(U32.is_eq(actual, expected))

def main() -> IO(Unit):
  do IO<Unit>:
    +arena : U32 <- IO.try(U32, Arena.create(64))
    bad_capacity : Result<&1, &1, U32 & String, U32> <- Io.ring_create(arena, 0, 4)
    Unit <- expect_failure_u32(bad_capacity)
    bad_item_size : Result<&1, &1, U32 & String, U32> <- Io.ring_create(arena, 2, 0)
    Unit <- expect_failure_u32(bad_item_size)
    overflow : Result<&1, &1, U32 & String, U32> <- Io.ring_create(arena, 4294967295, 2)
    Unit <- expect_failure_u32(overflow)
    outside_arena : Result<&1, &1, U32 & String, U32> <- Io.ring_create(arena, 17, 4)
    Unit <- expect_failure_u32(outside_arena)
    +ring : U32 <- IO.try(U32, Io.ring_create(arena, 2, 4))
    +buffer : U32 <- IO.try(U32, Buffer.create(Buffer.BufferU32{}, 1))
    empty_read : Result<&1, &1, U32 & String, Unit> <- Io.ring_read(ring, buffer)
    Unit <- expect_failure_unit(empty_read)
    Unit <- IO.try(Unit, Buffer.write_word(buffer, 0, 11))
    Unit <- IO.try(Unit, Io.ring_write(ring, buffer))
    Unit <- IO.try(Unit, Buffer.write_word(buffer, 0, 22))
    Unit <- IO.try(Unit, Io.ring_write(ring, buffer))
    full_write : Result<&1, &1, U32 & String, Unit> <- Io.ring_write(ring, buffer)
    Unit <- expect_failure_unit(full_write)
    count_full : U32 <- IO.try(U32, Io.ring_count(ring))
    Unit <- check_equal(count_full, 2)
    Unit <- IO.try(Unit, Io.ring_read(ring, buffer))
    first : U32 <- IO.try(U32, Buffer.read_word(buffer, 0))
    Unit <- check_equal(first, 11)
    Unit <- IO.try(Unit, Buffer.write_word(buffer, 0, 33))
    Unit <- IO.try(Unit, Io.ring_write(ring, buffer))
    Unit <- IO.try(Unit, Io.ring_read(ring, buffer))
    second : U32 <- IO.try(U32, Buffer.read_word(buffer, 0))
    Unit <- check_equal(second, 22)
    Unit <- IO.try(Unit, Io.ring_read(ring, buffer))
    third : U32 <- IO.try(U32, Buffer.read_word(buffer, 0))
    Unit <- check_equal(third, 33)
    count_empty : U32 <- IO.try(U32, Io.ring_count(ring))
    Unit <- check_equal(count_empty, 0)
    Unit <- IO.try(Unit, Io.ring_destroy(ring))
    stale_count : Result<&1, &1, U32 & String, U32> <- Io.ring_count(ring)
    Unit <- expect_failure_u32(stale_count)
    Unit <- IO.try(Unit, Buffer.destroy(buffer))
    Unit <- IO.try(Unit, Arena.destroy(arena))
    IO.pure(Unit, Unit{})
