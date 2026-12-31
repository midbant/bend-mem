import Base
import ../src/io.bend as Io
import ../src/arena.bend as Arena
import ../src/buffer.bend as Buffer
import ../src/ui.bend as Ui

# Packed RGBA colors used below: BG 252843775, TOP 387654143, PANEL 455092479,
# VIEW 168628735, BOTTOM 337125119, TEXT 3874354175, MUTED 2594881023, ACCENT 1404564991.

# Editor state threaded through the frame loop.
type Editor is Data:
  Editor{tab: U32, btab: U32, running: U32, frames: U32, fmt: U32, model: U32, color: U32, gx: F32, gy: F32, gz: F32, noise: F32, px: F32, py: F32, pz: F32, rx: F32, ry: F32, rz: F32}

def bool_to_u32(flag: Bool) -> U32:
  match flag:
    case True{}:
      1
    case False{}:
      0

def pick_tab_b(ca: Bool, cb: Bool, cc: Bool, cur: U32) -> U32:
  match ca:
    case True{}:
      0
    case False{}:
      match cb:
        case True{}:
          1
        case False{}:
          match cc:
            case True{}:
              2
            case False{}:
              cur

def pick_tab(a: U32, b: U32, c: U32, cur: U32) -> U32:
  pick_tab_b(U32.is_eq(a, 1), U32.is_eq(b, 1), U32.is_eq(c, 1), cur)

def pick_btab_b(ca: Bool, cb: Bool, cc: Bool, cd: Bool, cur: U32) -> U32:
  match ca:
    case True{}:
      0
    case False{}:
      match cb:
        case True{}:
          1
        case False{}:
          match cc:
            case True{}:
              2
            case False{}:
              match cd:
                case True{}:
                  3
                case False{}:
                  cur

def pick_btab(a: U32, b: U32, c: U32, d: U32, cur: U32) -> U32:
  pick_btab_b(U32.is_eq(a, 1), U32.is_eq(b, 1), U32.is_eq(c, 1), U32.is_eq(d, 1), cur)

def pick_running_b(cp: Bool, cs: Bool, cur: U32) -> U32:
  match cp:
    case True{}:
      1
    case False{}:
      match cs:
        case True{}:
          0
        case False{}:
          cur

def pick_running(play: U32, pause: U32, cur: U32) -> U32:
  pick_running_b(U32.is_eq(play, 1), U32.is_eq(pause, 1), cur)

def next_frames_b(rs: Bool, st: Bool, run: Bool, frames: U32) -> U32:
  match rs:
    case True{}:
      0
    case False{}:
      match st:
        case True{}:
          U32.add(frames, 1)
        case False{}:
          match run:
            case True{}:
              U32.add(frames, 1)
            case False{}:
              frames

def next_frames(restart: U32, step: U32, running: U32, frames: U32) -> U32:
  next_frames_b(U32.is_eq(restart, 1), U32.is_eq(step, 1), U32.is_eq(running, 1), frames)

def run_label_b(live: Bool) -> String:
  match live:
    case True{}:
      "LIVE"
    case False{}:
      "PAUSED"

def run_label(running: U32) -> String:
  run_label_b(U32.is_eq(running, 1))

def log_b(+ui: U32, ok: Bool, text: String) -> IO(Unit):
  match ok:
    case True{}:
      do IO<Unit>:
        Unit <- IO.try(Unit, Ui.log(ui, text))
        IO.pure(Unit, Unit{})
    case False{}:
      IO.pure(Unit, Unit{})

def log_if(+ui: U32, flag: U32, text: String) -> IO(Unit):
  log_b(ui, U32.is_eq(flag, 1), text)

def ed_tab(+ed: Editor) -> U32:
  match ed:
    case Editor{tab, btab, running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz}:
      tab

def ed_running(+ed: Editor) -> U32:
  match ed:
    case Editor{tab, btab, running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz}:
      running

def ed_frames(+ed: Editor) -> U32:
  match ed:
    case Editor{tab, btab, running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz}:
      frames

def skip_b(closed: Bool, live: Bool) -> Bool:
  match closed:
    case True{}:
      True{}
    case False{}:
      live

def skip_wait(window_closed: U32, running: U32) -> Bool:
  skip_b(U32.is_eq(window_closed, 1), U32.is_eq(running, 1))

# Top bar: simulation controls, status badges, and the right-hand tab toggle.
def top_bar(+ui: U32, +W: F32, +ed: Editor, +ms_text: String, +fps_text: String) -> IO(Editor):
  do IO<Editor>:
    Unit <- IO.try(Unit, Ui.panel_begin(ui, 0.0, 0.0, W, 54.0, 387654143))
    Unit <- IO.try(Unit, Ui.row_begin(ui))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 112.0, 30.0, "BEND", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 72.0, 30.0, "File", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 72.0, 30.0, "Edit", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 72.0, 30.0, "View", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 88.0, 30.0, "Project", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 72.0, 30.0, "Build", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 72.0, 30.0, "Help", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 280.0, 30.0, "No workspace  /  No scene", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 120.0, 30.0, ms_text, 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 112.0, 30.0, fps_text, 2594881023))
    Unit <- IO.try(Unit, Ui.row_end(ui))
    Unit <- IO.try(Unit, Ui.panel_end(ui))
    IO.pure(Editor, ed)
def left_panel(+ui: U32, +H: F32, +left_edge: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.panel_begin(ui, 8.0, 62.0, F32.sub(left_edge, 16.0), F32.sub(H, 350.0), 455092479))
    Unit <- IO.try(Unit, Ui.row_begin(ui))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 140.0, 28.0, "PROJECT", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 120.0, 28.0, "ASSETS", 2594881023))
    Unit <- IO.try(Unit, Ui.row_end(ui))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 252.0, 24.0, "WORKSPACE", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 252.0, 22.0, "No project opened", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 252.0, 18.0, "Open a folder to explore files.", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 252.0, 18.0, "Your project tree will appear here.", 2594881023))
    Unit <- IO.try(Unit, Ui.panel_end(ui))
    Unit <- IO.try(Unit, Ui.panel_begin(ui, 8.0, F32.sub(H, 282.0), F32.sub(left_edge, 16.0), 250.0, 455092479))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 252.0, 22.0, "OUTLINE", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 252.0, 18.0, "No scene hierarchy", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 252.0, 18.0, "Load a scene to see its objects.", 2594881023))
    Unit <- IO.try(Unit, Ui.panel_end(ui))
    IO.pure(Unit, Unit{})
def profiler_lines(+ui: U32, +ms_text: String, +fps_text: String, +bw: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 22.0, "GPU PROFILER", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 20.0, "Frame time     " ++ ms_text, 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 20.0, "Frame rate     " ++ fps_text, 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 20.0, "GPU activity   Waiting for scene", 2594881023))
    IO.pure(Unit, Unit{})
def shader_lines(+ui: U32, +bw: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 22.0, "SHADER COMPILER", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 20.0, "No shader selected", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 20.0, "Build output will appear here.", 2594881023))
    IO.pure(Unit, Unit{})
def interp_lines(+ui: U32, +bw: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 22.0, "BEND RUNTIME", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 20.0, "No project target selected", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 20.0, "Runtime status will appear here.", 2594881023))
    IO.pure(Unit, Unit{})
def console_box(+ui: U32, +x0: F32, +by: F32, +bw: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.console(ui, F32.add(x0, 16.0), F32.add(by, 44.0), F32.sub(bw, 24.0), 152.0))
    IO.pure(Unit, Unit{})

# Bottom tab content: the console or a summary card for the selected tab.
def bottom_pick(+ui: U32, console: Bool, prof: Bool, shader: Bool, +ms_text: String, +fps_text: String, +x0: F32, +bw: F32, +by: F32) -> IO(Unit):
  match console:
    case True{}:
      console_box(ui, x0, by, bw)
    case False{}:
      match prof:
        case True{}:
          profiler_lines(ui, ms_text, fps_text, F32.sub(bw, 24.0))
        case False{}:
          match shader:
            case True{}:
              shader_lines(ui, F32.sub(bw, 24.0))
            case False{}:
              interp_lines(ui, F32.sub(bw, 24.0))

def bottom_content(+ui: U32, +btab: U32, +ms_text: String, +fps_text: String, +x0: F32, +bw: F32, +by: F32) -> IO(Unit):
  bottom_pick(ui, U32.is_eq(btab, 0), U32.is_eq(btab, 1), U32.is_eq(btab, 2), ms_text, fps_text, x0, bw, by)

# Center: 3D viewport with a live overlay, and the bottom tab panel.
def center(+ui: U32, +W: F32, +H: F32, +left_edge: F32, +right_edge: F32, +ed: Editor, +ms_text: String, +fps_text: String) -> IO(Editor):
  match ed:
    case Editor{tab, btab, running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz}:
      do IO<Editor>:
        +x0: F32 = F32.add(left_edge, 8.0)
        +vw: F32 = F32.sub(F32.sub(right_edge, left_edge), 16.0)
        +vh: F32 = F32.sub(H, 292.0)
        +by: F32 = F32.sub(H, 222.0)
        Unit <- IO.try(Unit, Ui.panel_begin(ui, x0, 62.0, vw, F32.sub(vh, 4.0), 168628735))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        +scene_tab: U32 <- IO.try(U32, Ui.layout_tab(ui, 116.0, 30.0, "Scene", bool_to_u32(U32.is_eq(fmt, 0))))
        +game_tab: U32 <- IO.try(U32, Ui.layout_tab(ui, 116.0, 30.0, "Game", bool_to_u32(U32.is_eq(fmt, 1))))
        +code_tab: U32 <- IO.try(U32, Ui.layout_tab(ui, 116.0, 30.0, "Code", bool_to_u32(U32.is_eq(fmt, 2))))
        +asset_tab: U32 <- IO.try(U32, Ui.layout_tab(ui, 116.0, 30.0, "Assets", bool_to_u32(U32.is_eq(fmt, 3))))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 180.0, 30.0, "Perspective  |  Grid off", 2594881023))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        Unit <- IO.try(Unit, Ui.viewport(ui, F32.add(x0, 4.0), 98.0, F32.sub(vw, 12.0), F32.sub(vh, 54.0)))
        Unit <- IO.try(Unit, Ui.text_styled(ui, F32.add(x0, 24.0), 132.0, "SCENE VIEWPORT", 2, 1404564991))
        Unit <- IO.try(Unit, Ui.text_styled(ui, F32.add(x0, 24.0), 164.0, "Nothing to display yet", 3, 3874354175))
        Unit <- IO.try(Unit, Ui.text(ui, F32.add(x0, 24.0), 190.0, "Open a project and load a scene to begin.", 2594881023))
        Unit <- IO.try(Unit, Ui.panel_end(ui))
        Unit <- IO.try(Unit, Ui.panel_begin(ui, x0, by, vw, 184.0, 337125119))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        +b0: U32 <- IO.try(U32, Ui.layout_tab(ui, 132.0, 30.0, "Console", bool_to_u32(U32.is_eq(btab, 0))))
        +b1: U32 <- IO.try(U32, Ui.layout_tab(ui, 132.0, 30.0, "GPU Profiler", bool_to_u32(U32.is_eq(btab, 1))))
        +b2: U32 <- IO.try(U32, Ui.layout_tab(ui, 132.0, 30.0, "Shaders", bool_to_u32(U32.is_eq(btab, 2))))
        +b3: U32 <- IO.try(U32, Ui.layout_tab(ui, 132.0, 30.0, "Runtime", bool_to_u32(U32.is_eq(btab, 3))))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        Unit <- bottom_content(ui, btab, ms_text, fps_text, x0, vw, by)
        Unit <- IO.try(Unit, Ui.panel_end(ui))
        IO.pure(Editor, Editor{tab, pick_btab(b0, b1, b2, b3, btab), running, frames, pick_btab(scene_tab, game_tab, code_tab, asset_tab, fmt), model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz})
def inspector_panel(+ui: U32, +ed: Editor) -> IO(Editor):
  do IO<Editor>:
    Unit <- IO.try(Unit, Ui.text_styled(ui, 12.0, 68.0, "INSPECTOR", 2, 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 22.0, "No selection", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Select a project file or scene object.", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Properties", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Transform", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Metadata", 2594881023))
    IO.pure(Editor, ed)
def diagnostics_panel(+ui: U32, +W: F32, +ed: Editor, +ms_text: String, +fps_text: String) -> IO(Editor):
  do IO<Editor>:
    Unit <- IO.try(Unit, Ui.text_styled(ui, 12.0, 68.0, "DIAGNOSTICS", 2, 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "Frame " ++ U32.show(ed_frames(ed)), 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "Frame time  " ++ ms_text, 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "Frame rate  " ++ fps_text, 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "Backend  auto select", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "Runtime  " ++ run_label(ed_running(ed)), 2594881023))
    IO.pure(Editor, ed)
def read_byte_b(+ui: U32, use_draft: Bool, +index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  match use_draft:
    case True{}:
      Ui.input_text_draft_byte(ui, index)
    case False{}:
      Ui.input_text_byte(ui, index)

def join_b(at_end: Bool, +b: U32, tail: String) -> String:
  match at_end:
    case True{}:
      SNil{}
    case False{}:
      SCon{Chr{b}, tail}

def read_text(fuel: Nat, +ui: U32, +draft: U32, +index: U32) -> IO(String):
  match fuel:
    case 0n:
      IO.pure(String, SNil{})
    case 1n+rest:
      do IO<String>:
        +b: U32 <- IO.try(U32, read_byte_b(ui, U32.is_eq(draft, 1), index))
        +tail: String <- read_text(rest, ui, draft, U32.add(index, 1))
        IO.pure(String, join_b(U32.is_eq(b, 0), b, tail))

def is_empty(s: String) -> Bool:
  match s:
    case SNil{}:
      True{}
    case SCon{h, t}:
      False{}

def send_b(+ui: U32, empty: Bool, +msg: String) -> IO(Unit):
  match empty:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      do IO<Unit>:
        Unit <- IO.try(Unit, Ui.log(ui, "You: " ++ msg))
        Unit <- IO.try(Unit, Ui.log(ui, "AI: placeholder - no model connected"))
        IO.pure(Unit, Unit{})

def send_message(+ui: U32, +msg: String) -> IO(Unit):
  send_b(ui, is_empty(msg), msg)

# Enter submits the field's committed text; the Send button submits the live draft.
def chat_b(+ui: U32, committed: Bool, clicked: Bool) -> IO(Unit):
  match committed:
    case True{}:
      do IO<Unit>:
        +msg: String <- read_text(255n, ui, 0, 0)
        Unit <- send_message(ui, msg)
        IO.pure(Unit, Unit{})
    case False{}:
      match clicked:
        case True{}:
          do IO<Unit>:
            +msg: String <- read_text(255n, ui, 1, 0)
            Unit <- send_message(ui, msg)
            IO.pure(Unit, Unit{})
        case False{}:
          IO.pure(Unit, Unit{})

def chat_panel(+ui: U32, +W: F32, +ed: Editor) -> IO(Editor):
  do IO<Editor>:
    Unit <- IO.try(Unit, Ui.text_styled(ui, 12.0, 68.0, "AI ASSISTANT", 2, 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "Project-aware coding companion", 2594881023))
    Unit <- IO.try(Unit, Ui.console(ui, F32.sub(W, 340.0), 132.0, 316.0, 218.0))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "No model connected", 2594881023))
    Unit <- IO.try(Unit, Ui.row_begin(ui))
    +committed: U32 <- IO.try(U32, Ui.layout_input_text(ui, 236.0, 32.0, "Ask about your project", ""))
    +clicked: U32 <- IO.try(U32, Ui.layout_button(ui, 72.0, 32.0, "Send"))
    Unit <- IO.try(Unit, Ui.row_end(ui))
    Unit <- chat_b(ui, U32.is_eq(committed, 1), U32.is_eq(clicked, 1))
    IO.pure(Editor, ed)
def right_pick(+ui: U32, +W: F32, +ed: Editor, insp: Bool, diag: Bool, +ms_text: String, +fps_text: String) -> IO(Editor):
  match insp:
    case True{}:
      inspector_panel(ui, ed)
    case False{}:
      match diag:
        case True{}:
          diagnostics_panel(ui, W, ed, ms_text, fps_text)
        case False{}:
          chat_panel(ui, W, ed)

def right_content(+ui: U32, +W: F32, +ed: Editor, +ms_text: String, +fps_text: String) -> IO(Editor):
  right_pick(ui, W, ed, U32.is_eq(ed_tab(ed), 0), U32.is_eq(ed_tab(ed), 1), ms_text, fps_text)

# Right sidebar: inspector, diagnostics, or AI chat, selected by the top-bar toggle.
def right_panel(+ui: U32, +W: F32, +H: F32, +right_edge: F32, +ed: Editor, +ms_text: String, +fps_text: String) -> IO(Editor):
  match ed:
    case Editor{tab, btab, running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz}:
      do IO<Editor>:
        Unit <- IO.try(Unit, Ui.panel_begin(ui, F32.add(right_edge, 8.0), 62.0, F32.sub(F32.sub(W, right_edge), 16.0), F32.sub(H, 100.0), 455092479))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        +i0: U32 <- IO.try(U32, Ui.layout_tab(ui, 104.0, 30.0, "Inspector", bool_to_u32(U32.is_eq(tab, 0))))
        +i1: U32 <- IO.try(U32, Ui.layout_tab(ui, 104.0, 30.0, "Debug", bool_to_u32(U32.is_eq(tab, 1))))
        +i2: U32 <- IO.try(U32, Ui.layout_tab(ui, 104.0, 30.0, "AI Chat", bool_to_u32(U32.is_eq(tab, 2))))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        +selected: Editor = Editor{pick_tab(i0, i1, i2, tab), btab, running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz}
        +next: Editor <- right_content(ui, W, selected, ms_text, fps_text)
        Unit <- IO.try(Unit, Ui.panel_end(ui))
        IO.pure(Editor, next)
def status_bar(+ui: U32, +W: F32, +H: F32, +ed: Editor) -> IO(Unit):
  do IO<Unit>:
    +y: F32 = F32.sub(H, 28.0)
    Unit <- IO.try(Unit, Ui.panel(ui, 0.0, y, W, 28.0, 387654143))
    Unit <- IO.try(Unit, Ui.text_styled(ui, 14.0, F32.sub(H, 9.0), "READY", 0, 1404564991))
    Unit <- IO.try(Unit, Ui.text_styled(ui, 104.0, F32.sub(H, 9.0), "No workspace", 0, 2594881023))
    Unit <- IO.try(Unit, Ui.text_styled(ui, 252.0, F32.sub(H, 9.0), "No scene", 0, 2594881023))
    Unit <- IO.try(Unit, Ui.text_styled(ui, F32.sub(W, 228.0), F32.sub(H, 9.0), "BEND 2  |  UI ENGINE", 0, 2594881023))
    Unit <- IO.try(Unit, Ui.text_styled(ui, F32.sub(W, 92.0), F32.sub(H, 9.0), run_label(ed_running(ed)), 0, 1404564991))
    IO.pure(Unit, Unit{})
def draw_frame(+ui: U32, +W: F32, +H: F32, +dt: F32, +ed: Editor) -> IO(Editor):
  do IO<Editor>:
    +ms: F32 = F32.mul(dt, 1000.0)
    +ms_text: String = U32.show(F32.to_u32(ms)) ++ " ms"
    +fps_text: String = U32.show(F32.to_u32(F32.div(1000.0, F32.add(ms, 0.001)))) ++ " FPS"
    Unit <- IO.try(Unit, Ui.panel(ui, 0.0, 0.0, W, H, 252843775))
    +e1: Editor <- top_bar(ui, W, ed, ms_text, fps_text)
    +left_edge: F32 <- IO.try(F32, Ui.splitter(ui, 101, 281.0, 62.0, 6.0, F32.sub(H, 100.0), 1, 284.0, 220.0, 420.0))
    +right_edge: F32 <- IO.try(F32, Ui.splitter(ui, 102, F32.sub(W, 355.0), 62.0, 6.0, F32.sub(H, 100.0), 1, F32.sub(W, 352.0), F32.sub(W, 520.0), F32.sub(W, 280.0)))
    Unit <- left_panel(ui, H, left_edge)
    +e2: Editor <- center(ui, W, H, left_edge, right_edge, e1, ms_text, fps_text)
    +e3: Editor <- right_panel(ui, W, H, right_edge, e2, ms_text, fps_text)
    Unit <- status_bar(ui, W, H, e3)
    IO.pure(Editor, e3)
def wait_until_input(closed: Bool, ui: U32) -> IO(Unit):
  match closed:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      IO.try(Unit, Ui.wait_events(ui))

def run_loop(fuel: Nat, closed: Bool, +ed: Editor, +window: U32, +ui: U32, +arena: U32, +buffer: U32) -> IO(Unit):
  match fuel:
    case 0n:
      IO.pure(Unit, Unit{})
    case 1n+rest:
      match closed:
        case True{}:
          IO.pure(Unit, Unit{})
        case False{}:
          do IO<Unit>:
            Unit <- IO.try(Unit, Arena.reset(arena))
            +polled: U32 <- IO.try(U32, Io.poll(window, arena))
            +W: F32 <- IO.try(F32, Ui.width(ui))
            +H: F32 <- IO.try(F32, Ui.height(ui))
            +dt: F32 <- IO.try(F32, Io.delta_time(window))
            Unit <- IO.try(Unit, Ui.begin(ui))
            +next_ed: Editor <- draw_frame(ui, W, H, dt, ed)
            Unit <- IO.try(Unit, Ui.end(ui))
            +window_closed: U32 <- IO.try(U32, Ui.should_close(ui))
            Unit <- wait_until_input(skip_wait(window_closed, ed_running(next_ed)), ui)
            run_loop(rest, U32.is_eq(window_closed, 1), next_ed, window, ui, arena, buffer)

def create_ui(use_existing_gfx: Bool, window: U32, gfx: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  match use_existing_gfx:
    case True{}:
      Ui.init_with_gfx(window, gfx)
    case False{}:
      Ui.init(window)

def run_ui(+window: U32, gfx: U32, use_existing_gfx: Bool) -> IO(Unit):
  do IO<Unit>:
    +ui: U32 <- IO.try(U32, create_ui(use_existing_gfx, window, gfx))
    +arena: U32 <- IO.try(U32, Arena.create(65536))
    +buffer: U32 <- IO.try(U32, Buffer.create(Buffer.BufferU32{}, 1))
    Unit <- IO.try(Unit, Ui.inspector_bind(ui, arena, buffer))
    IO.print("BEND IDE: close the window to exit")
    Unit <- IO.try(Unit, Ui.log(ui, "BEND IDE started"))
    Unit <- IO.try(Unit, Ui.log(ui, "Immediate UI initialized"))
    Unit <- IO.try(Unit, Ui.log(ui, "Scene viewport initialized; no scene loaded"))
    Unit <- run_loop(4294967295n, False{}, Editor{0, 0, 1, 0, 0, 0, 0, 0.0, F32.neg(9.81), 0.0, 0.2, 0.0, 2.0, F32.neg(8.0), 0.0, 0.0, 0.0}, window, ui, arena, buffer)
    Unit <- IO.try(Unit, Ui.shutdown(ui))
    Unit <- IO.try(Unit, Io.shutdown(window))
    Unit <- IO.try(Unit, Buffer.destroy(buffer))
    Unit <- IO.try(Unit, Arena.destroy(arena))
    IO.pure(Unit, Unit{})

def main() -> IO(Unit):
  do IO<Unit>:
    +window: U32 <- IO.try(U32, Io.init(1920, 1080, 0))
    Unit <- run_ui(window, 0, False{})
    IO.pure(Unit, Unit{})
