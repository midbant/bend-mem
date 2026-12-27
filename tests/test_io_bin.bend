import Base
import ../src/core.bend as Core
import ../src/io_bin.bend as IoBin

def expect_failure_u32(result: Result<&1, &1, U32 & String, U32>) -> IO(Unit):
  match result:
    case Fail{error}:
      IO.pure(Unit, Unit{})
    case Done{value}:
      IO.die(Unit, 1, "expected binary I/O to reject invalid input")

def main() -> IO(Unit):
  do IO<Unit>:
    +arena : U32 <- IO.try(U32, Core.Arena.create(32))
    +offset : U32 <- IO.try(U32, Core.Arena.alloc(arena, 8, 4))
    +buffer : U32 <- IO.try(U32, Core.Buffer.create(Core.Buffer.BufferU32{}, 1))
    Unit <- IO.try(Unit, Core.Buffer.write_word(buffer, 0, 123))
    written : U32 <- IO.try(U32, IoBin.binary_write_buffer("build/io_bin_api.bin", buffer, 1414743380, 1))
    Unit <- match U32.is_eq(written, 28):
      case True{}:
        IO.pure(Unit, Unit{})
      case False{}:
        IO.die(Unit, 1, "binary file size mismatch")
    size : U32 <- IO.try(U32, IoBin.binary_read_into_arena("build/io_bin_api.bin", arena, offset, 8, 1414743380, 1))
    Unit <- match U32.is_eq(size, 4):
      case True{}:
        IO.pure(Unit, Unit{})
      case False{}:
        IO.die(Unit, 1, "binary payload size mismatch")
    bad_magic : Result<&1, &1, U32 & String, U32> <- IoBin.binary_read_into_arena("build/io_bin_api.bin", arena, offset, 8, 1, 1)
    Unit <- expect_failure_u32(bad_magic)
    raw_written : U32 <- IO.try(U32, IoBin.file_write_buffer("build/io_bin_raw.bin", buffer))
    raw_read : U32 <- IO.try(U32, IoBin.file_read_into_arena("build/io_bin_raw.bin", arena, offset, 8))
    Unit <- match U32.is_eq(raw_written, raw_read):
      case True{}:
        IO.pure(Unit, Unit{})
      case False{}:
        IO.die(Unit, 1, "raw file I/O size mismatch")
    Unit <- IO.try(Unit, Core.Buffer.destroy(buffer))
    Unit <- IO.try(Unit, Core.Arena.destroy(arena))
    IO.pure(Unit, Unit{})
