import Base
import ../src/core.bend as Core

def main() -> IO(Unit):
  do IO<Unit>:
    +arena : U32 <- IO.try(U32, Core.Arena.create(32))
    Unit <- IO.try(Unit, Core.Arena.destroy(arena))
    +pool : U32 <- IO.try(U32, Core.Pool.create(4, 1))
    Unit <- IO.try(Unit, Core.Pool.destroy(pool))
    +buffer : U32 <- IO.try(U32, Core.Buffer.create(Core.Buffer.BufferU32{}, 1))
    Unit <- IO.try(Unit, Core.Buffer.destroy(buffer))
    +memory : U32 <- IO.try(U32, Core.Mem.alloc(4))
    Unit <- IO.try(Unit, Core.Mem.free(memory))
    IO.pure(Unit, Unit{})
