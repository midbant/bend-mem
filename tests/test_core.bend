import Base
import ../src/arena.bend as Arena
import ../src/pool.bend as Pool
import ../src/buffer.bend as Buffer
import ../src/mem.bend as Mem

def main() -> IO(Unit):
  do IO<Unit>:
    +arena : U32 <- IO.try(U32, Arena.create(32))
    Unit <- IO.try(Unit, Arena.destroy(arena))
    +pool : U32 <- IO.try(U32, Pool.create(4, 1))
    Unit <- IO.try(Unit, Pool.destroy(pool))
    +buffer : U32 <- IO.try(U32, Buffer.create(Buffer.BufferU32{}, 1))
    Unit <- IO.try(Unit, Buffer.destroy(buffer))
    +memory : U32 <- IO.try(U32, Mem.alloc(4))
    Unit <- IO.try(Unit, Mem.free(memory))
    IO.pure(Unit, Unit{})
