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
            Unit <- IO.try(Unit, Ui.panel(ui, 20.0, 20.0, 280.0, 430.0, 539704575))
            Unit <- IO.try(Unit, Ui.panel(ui, 20.0, 20.0, 280.0, 52.0, 759324927))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 36.0, "bend-SDK", 4294967295))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 112.0, "Immediate Mode UI", 3100172031))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 144.0, "GLFW / OpenGL", 2191112447))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 190.0, "Editor layout prototype", 3100172031))
            Unit <- IO.try(Unit, Ui.button(ui, 40.0, 370.0, 120.0, 42.0, "Close"))
            Unit <- IO.try(Unit, Ui.panel(ui, 320.0, 20.0, 340.0, 430.0, 286860287))
            Unit <- IO.try(Unit, Ui.panel(ui, 680.0, 20.0, 260.0, 430.0, 539704575))
            Unit <- IO.try(Unit, Ui.panel(ui, 680.0, 20.0, 260.0, 52.0, 759324927))
            Unit <- IO.try(Unit, Ui.text(ui, 700.0, 36.0, "INSPECTOR", 4294967295))
            Unit <- IO.try(Unit, Ui.panel(ui, 20.0, 470.0, 920.0, 150.0, 539704575))
            Unit <- IO.try(Unit, Ui.panel(ui, 20.0, 470.0, 920.0, 34.0, 759324927))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 480.0, "CONSOLE", 4294967295))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 520.0, "bend-SDK v2.0", 3100172031))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 548.0, "UI prototype", 3100172031))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 576.0, "console ready", 2191112447))
            +clicked: U32 <- IO.try(U32, Ui.button(ui, 40.0, 370.0, 120.0, 42.0, "Close"))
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
