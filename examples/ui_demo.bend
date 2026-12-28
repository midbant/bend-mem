import Base
import ../src/io.bend as Io
import ../src/arena.bend as Arena
import ../src/buffer.bend as Buffer
import ../src/ui.bend as Ui

def log_click(close_clicked: Bool, test_clicked: Bool, ui: U32) -> IO(Unit):
  match close_clicked:
    case True{}:
      do IO<Unit>:
        Unit <- IO.try(Unit, Ui.log(ui, "Close clicked"))
        IO.pure(Unit, Unit{})
    case False{}:
      match test_clicked:
        case True{}:
          do IO<Unit>:
            Unit <- IO.try(Unit, Ui.log(ui, "Test button clicked"))
            IO.pure(Unit, Unit{})
        case False{}:
          IO.pure(Unit, Unit{})

def select_inspector_tab(inspector_clicked: Bool, active_tab: U32) -> U32:
  match inspector_clicked:
    case True{}:
      0
    case False{}:
      active_tab

def select_tab(inspector_clicked: Bool, chat_clicked: Bool, active_tab: U32) -> U32:
  match chat_clicked:
    case True{}:
      1
    case False{}:
      select_inspector_tab(inspector_clicked, active_tab)

def tab_marker_x(chat_active: Bool, inspector_x: F32) -> F32:
  match chat_active:
    case True{}:
      F32.add(inspector_x, 132.0)
    case False{}:
      F32.add(inspector_x, 12.0)

def render_tab_content(chat_active: Bool, ui: U32, inspector_x: F32) -> IO(Unit):
  match chat_active:
    case True{}:
      IO.try(Unit, Ui.text(ui, F32.add(inspector_x, 20.0), 88.0, "AI CHAT", 4294967295))
    case False{}:
      do IO<Unit>:
        Unit <- IO.try(Unit, Ui.text(ui, F32.add(inspector_x, 20.0), 88.0, "INSPECTOR", 4294967295))
        IO.try(Unit, Ui.inspector(ui, F32.add(inspector_x, 20.0), 118.0))

def exit_requested(button_clicked: Bool, window_closed: U32) -> Bool:
  match button_clicked:
    case True{}:
      True{}
    case False{}:
      U32.is_eq(window_closed, 1)

def run_loop(fuel: Nat, closed: Bool, active_tab: U32, +window: U32, +ui: U32, +arena: U32, +buffer: U32) -> IO(Unit):
  match fuel:
    case 0n:
      IO.pure(Unit, Unit{})
    case 1n+rest:
      match closed:
        case True{}:
          IO.pure(Unit, Unit{})
        case False{}:
          do IO<Unit>:
            +window_width: F32 <- IO.try(F32, Ui.width(ui))
            +window_height: F32 <- IO.try(F32, Ui.height(ui))
            +console_y: F32 = F32.sub(window_height, 180.0)
            +content_height: F32 = F32.sub(window_height, 220.0)
            +viewport_width: F32 = F32.sub(window_width, 620.0)
            +inspector_x: F32 = F32.sub(window_width, 280.0)
            +console_width: F32 = F32.sub(window_width, 40.0)
            +button_y: F32 = F32.sub(window_height, 242.0)
            Unit <- IO.try(Unit, Ui.begin(ui))
            Unit <- IO.try(Unit, Ui.panel(ui, 20.0, 20.0, 280.0, content_height, 539704575))
            Unit <- IO.try(Unit, Ui.panel(ui, 20.0, 20.0, 280.0, 52.0, 759324927))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 36.0, "bend-SDK", 4294967295))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 112.0, "Immediate UI", 3100172031))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 144.0, "GLFW / OpenGL", 2191112447))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, 190.0, "Editor layout", 3100172031))
            +test_clicked: U32 <- IO.try(U32, Ui.button(ui, 40.0, F32.sub(button_y, 52.0), 120.0, 42.0, "Test Log"))
            +clicked: U32 <- IO.try(U32, Ui.button(ui, 40.0, button_y, 120.0, 42.0, "Close"))
            Unit <- log_click(U32.is_eq(clicked, 1), U32.is_eq(test_clicked, 1), ui)
            Unit <- IO.try(Unit, Ui.viewport(ui, 320.0, 20.0, viewport_width, content_height))
            Unit <- IO.try(Unit, Ui.panel(ui, inspector_x, 20.0, 260.0, content_height, 539704575))
            Unit <- IO.try(Unit, Ui.panel(ui, inspector_x, 20.0, 260.0, 52.0, 759324927))
            +inspector_tab_clicked: U32 <- IO.try(U32, Ui.button(ui, F32.add(inspector_x, 12.0), 28.0, 112.0, 32.0, "INSPECTOR"))
            +chat_tab_clicked: U32 <- IO.try(U32, Ui.button(ui, F32.add(inspector_x, 136.0), 28.0, 112.0, 32.0, "AI CHAT"))
            +next_tab: U32 = select_tab(U32.is_eq(inspector_tab_clicked, 1), U32.is_eq(chat_tab_clicked, 1), active_tab)
            Unit <- IO.try(Unit, Ui.panel(ui, tab_marker_x(U32.is_eq(next_tab, 1), inspector_x), 64.0, 112.0, 3.0, 1929379839))
            Unit <- render_tab_content(U32.is_eq(next_tab, 1), ui, inspector_x)
            Unit <- IO.try(Unit, Ui.panel(ui, 20.0, console_y, console_width, 160.0, 539704575))
            Unit <- IO.try(Unit, Ui.panel(ui, 20.0, console_y, console_width, 34.0, 759324927))
            Unit <- IO.try(Unit, Ui.text(ui, 40.0, F32.add(console_y, 10.0), "CONSOLE", 4294967295))
            Unit <- IO.try(Unit, Ui.console(ui, 40.0, F32.add(console_y, 48.0), F32.sub(console_width, 40.0), 104.0))
            +window_closed: U32 <- IO.try(U32, Ui.should_close(ui))
            Unit <- IO.try(Unit, Ui.end(ui))
            run_loop(rest, exit_requested(U32.is_eq(clicked, 1), window_closed), next_tab, window, ui, arena, buffer)

def main() -> IO(Unit):
  do IO<Unit>:
    +window: U32 <- IO.try(U32, Io.init(960, 640, 0))
    +ui: U32 <- IO.try(U32, Ui.init(window))
    +arena: U32 <- IO.try(U32, Arena.create(64))
    +buffer: U32 <- IO.try(U32, Buffer.create(Buffer.BufferU32{}, 1))
    IO.print("bend-mem v2.0 UI demo: click Close to exit")
    Unit <- IO.try(Unit, Ui.log(ui, "bend-SDK started"))
    Unit <- IO.try(Unit, Ui.log(ui, "Immediate UI initialized"))
    Unit <- IO.try(Unit, Ui.log(ui, "3D viewport ready"))
    Unit <- IO.try(Unit, Ui.log(ui, "console ready"))
    Unit <- run_loop(4294967295n, False{}, 0, window, ui, arena, buffer)
    Unit <- IO.try(Unit, Ui.shutdown(ui))
    Unit <- IO.try(Unit, Io.shutdown(window))
    Unit <- IO.try(Unit, Buffer.destroy(buffer))
    Unit <- IO.try(Unit, Arena.destroy(arena))
    IO.pure(Unit, Unit{})
