import Base
import ../src/io.bend as Io
import ../src/arena.bend as Arena
import ../src/buffer.bend as Buffer
import ../src/ui.bend as Ui

def exit_requested(button_clicked: Bool, window_closed: U32) -> Bool:
  match button_clicked:
    case True{}:
      True{}
    case False{}:
      U32.is_eq(window_closed, 1)

def run_loop(fuel: Nat, closed: Bool, +window: U32, +ui: U32, +arena: U32, +buffer: U32) -> IO(Unit):
  match fuel:
    case 0n:
      IO.pure(Unit, Unit{})
    case 1n+rest:
      match closed:
        case True{}:
          IO.pure(Unit, Unit{})
        case False{}:
          do IO<Unit>:
            Unit <- IO.try(Unit, Ui.begin(ui))
            Unit <- IO.try(Unit, Ui.panel(ui, 180.0, 130.0, 600.0, 360.0, 539704575))
            Unit <- IO.try(Unit, Ui.panel(ui, 180.0, 130.0, 600.0, 52.0, 759324927))
            Unit <- IO.try(Unit, Ui.text(ui, 218.0, 148.0, "bend-mem v2.0", 4294967295))
            Unit <- IO.try(Unit, Ui.text(ui, 220.0, 224.0, "Immediate Mode UI prototype", 3100172031))
            Unit <- IO.try(Unit, Ui.text(ui, 220.0, 258.0, "GLFW / OpenGL", 2191112447))
            Unit <- IO.try(Unit, Ui.panel(ui, 180.0, 470.0, 600.0, 160.0, 539704575))
            Unit <- IO.try(Unit, Ui.panel(ui, 180.0, 470.0, 600.0, 34.0, 759324927))
            Unit <- IO.try(Unit, Ui.text(ui, 200.0, 480.0, "CONSOLE", 4294967295))
            Unit <- IO.try(Unit, Ui.text(ui, 200.0, 518.0, "bend-SDK v2.0", 3100172031))
            Unit <- IO.try(Unit, Ui.text(ui, 200.0, 548.0, "UI prototype", 3100172031))
            Unit <- IO.try(Unit, Ui.text(ui, 200.0, 578.0, "console ready", 2191112447))
            +clicked: U32 <- IO.try(U32, Ui.button(ui, 650.0, 420.0, 100.0, 42.0, "Close"))
            +window_closed: U32 <- IO.try(U32, Ui.should_close(ui))
            Unit <- IO.try(Unit, Ui.end(ui))
            run_loop(rest, exit_requested(U32.is_eq(clicked, 1), window_closed), window, ui, arena, buffer)

def main() -> IO(Unit):
  do IO<Unit>:
    +window: U32 <- IO.try(U32, Io.init(960, 640, 0))
    +ui: U32 <- IO.try(U32, Ui.init(window))
    +arena: U32 <- IO.try(U32, Arena.create(64))
    +buffer: U32 <- IO.try(U32, Buffer.create(Buffer.BufferU32{}, 1))
    IO.print("bend-mem v2.0 UI demo: click Close to exit")
    Unit <- run_loop(4294967295n, False{}, window, ui, arena, buffer)
    Unit <- IO.try(Unit, Ui.shutdown(ui))
    Unit <- IO.try(Unit, Io.shutdown(window))
    Unit <- IO.try(Unit, Buffer.destroy(buffer))
    Unit <- IO.try(Unit, Arena.destroy(arena))
    IO.pure(Unit, Unit{})
