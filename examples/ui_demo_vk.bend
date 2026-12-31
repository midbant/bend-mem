import Base
import ../src/io.bend as Io
import ../src/gfx_vk.bend as Gfx
import ./ui_demo.bend as Demo

def main() -> IO(Unit):
  do IO<Unit>:
    +window: U32 <- IO.try(U32, Io.init_vk(960, 640, 0))
    +gfx: U32 <- IO.try(U32, Gfx.init(window))
    Unit <- Demo.run_ui(window, gfx, True{})
    IO.pure(Unit, Unit{})
