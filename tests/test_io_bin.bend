import Base
import ../src/arena.bend as Arena
import ../src/buffer.bend as Buffer
import ../src/io_bin.bend as IoBin

def expect_failure_u32(result: Result<&1, &1, U32 & String, U32>) -> IO(Unit):
  match result:
    case Fail{error}:
      IO.pure(Unit, Unit{})
    case Done{value}:
      IO.die(Unit, 1, "expected binary I/O to reject invalid input")

def expect_bool(value: Bool, message: String) -> IO(Unit):
  match value:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      IO.die(Unit, 1, message)

def expect_equal_u32(actual: U32, expected: U32, message: String) -> IO(Unit):
  expect_bool(U32.is_eq(actual, expected), message)

def main() -> IO(Unit):
  do IO<Unit>:
    +arena : U32 <- IO.try(U32, Arena.create(32))
    +offset : U32 <- IO.try(U32, Arena.alloc(arena, 8, 4))
    +buffer : U32 <- IO.try(U32, Buffer.create(Buffer.BufferU32{}, 1))
    Unit <- IO.try(Unit, Buffer.write_word(buffer, 0, 123))
    written : U32 <- IO.try(U32, IoBin.binary_write_buffer("build/io_bin_api.bin", buffer, 1414743380, 1))
    Unit <- expect_equal_u32(written, 28, "binary file size mismatch")
    size : U32 <- IO.try(U32, IoBin.binary_read_into_arena("build/io_bin_api.bin", arena, offset, 8, 1414743380, 1))
    Unit <- expect_equal_u32(size, 4, "binary payload size mismatch")
    bad_magic : Result<&1, &1, U32 & String, U32> <- IoBin.binary_read_into_arena("build/io_bin_api.bin", arena, offset, 8, 1, 1)
    Unit <- expect_failure_u32(bad_magic)
    raw_written : U32 <- IO.try(U32, IoBin.file_write_buffer("build/io_bin_raw.bin", buffer))
    raw_read : U32 <- IO.try(U32, IoBin.file_read_into_arena("build/io_bin_raw.bin", arena, offset, 8))
    Unit <- expect_equal_u32(raw_written, raw_read, "raw file I/O size mismatch")
    Unit <- IO.try(Unit, Buffer.destroy(buffer))
    Unit <- IO.try(Unit, Arena.destroy(arena))
    IO.pure(Unit, Unit{})
