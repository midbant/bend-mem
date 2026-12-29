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
  match ed:
    case Editor{tab, btab, running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz}:
      do IO<Editor>:
        Unit <- IO.try(Unit, Ui.panel_begin(ui, 0.0, 0.0, W, 48.0, 455092479))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 240.0, 32.0, "bend-SDK v2.0.0", 3874354175))
        +play: U32 <- IO.try(U32, Ui.layout_button(ui, 80.0, 32.0, "Play"))
        +pause: U32 <- IO.try(U32, Ui.layout_button(ui, 96.0, 32.0, "Pause"))
        +step: U32 <- IO.try(U32, Ui.layout_button(ui, 80.0, 32.0, "Step"))
        +restart: U32 <- IO.try(U32, Ui.layout_button(ui, 128.0, 32.0, "Restart"))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 160.0, 32.0, "Vulkan 1.3", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 112.0, 32.0, ms_text, 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 128.0, 32.0, fps_text, 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 128.0, 32.0, "GPU 8 MB", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, F32.sub(W, 1888.0), 32.0, "", 3874354175))
        +t0: U32 <- IO.try(U32, Ui.layout_tab(ui, 160.0, 32.0, "Inspector", bool_to_u32(U32.is_eq(tab, 0))))
        +t1: U32 <- IO.try(U32, Ui.layout_tab(ui, 192.0, 32.0, "Diagnostics", bool_to_u32(U32.is_eq(tab, 1))))
        +t2: U32 <- IO.try(U32, Ui.layout_tab(ui, 128.0, 32.0, "AI Chat", bool_to_u32(U32.is_eq(tab, 2))))
        +rebuild: U32 <- IO.try(U32, Ui.layout_button(ui, 128.0, 32.0, "Rebuild"))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        Unit <- IO.try(Unit, Ui.panel_end(ui))
        Unit <- log_if(ui, play, "Simulation: play")
        Unit <- log_if(ui, pause, "Simulation: pause")
        Unit <- log_if(ui, restart, "Simulation: restart")
        Unit <- log_if(ui, rebuild, "Rebuild requested - placeholder")
        IO.pure(Editor, Editor{pick_tab(t0, t1, t2, tab), btab, pick_running(play, pause, running), next_frames(restart, step, running, frames), fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz})

# Left sidebar: static project tree and compute pipeline summary.
def left_panel(+ui: U32, +H: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.panel_begin(ui, 8.0, 56.0, 280.0, F32.sub(H, 320.0), 455092479))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 20.0, "PROJECT TREE", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "bend-SDK/", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "  src", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    ui.bend", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    io.bend", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    gfx-vk.bend", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    arena.bend", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    buffer.bend", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "  native", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    ui.c ui.h", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    io-glfw.c", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    gfx-vk.c", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    gfx-gl.c", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    camera3d.c", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "  shaders", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    gfx-ecs.vert", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    gfx-ecs.frag", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "  examples", 2594881023))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    ui-demo.bend", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    ui-demo-vk", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "    gfx-ecs-demo", 3874354175))
    Unit <- IO.try(Unit, Ui.panel_end(ui))
    Unit <- IO.try(Unit, Ui.panel_begin(ui, 8.0, F32.sub(H, 256.0), 280.0, 248.0, 455092479))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 20.0, "COMPUTE PIPELINE", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "Shader: 100k", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "Dispatch: 3907", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "Workgroup: 256", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "SSBO 0: UVEC2", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 264.0, 18.0, "SSBO size: 8 MB", 3874354175))
    Unit <- IO.try(Unit, Ui.panel_end(ui))
    IO.pure(Unit, Unit{})

# Viewport dots advance with the frame counter; they are a stand-in overlay, not the GPU buffer.
def dots(n: Nat, +ui: U32, +vx: F32, +vy: F32, +vw: U32, +vh: U32, +i: U32, +f: U32) -> IO(Unit):
  match n:
    case 0n:
      IO.pure(Unit, Unit{})
    case 1n+rest:
      do IO<Unit>:
        +px: U32 = U32.mod(U32.add(U32.mul(i, 37), U32.mul(f, 3)), vw)
        +py: U32 = U32.mod(U32.add(U32.mul(i, 91), U32.mul(f, 2)), vh)
        Unit <- IO.try(Unit, Ui.panel(ui, F32.add(vx, U32.to_f32(px)), F32.add(vy, U32.to_f32(py)), 3.0, 3.0, 1404564991))
        Unit <- dots(rest, ui, vx, vy, vw, vh, U32.add(i, 1), f)
        IO.pure(Unit, Unit{})

def profiler_lines(+ui: U32, +ms_text: String, +fps_text: String, +bw: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 18.0, "GPU PROFILER", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 18.0, "Frame time: " ++ ms_text, 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 18.0, "Frame rate: " ++ fps_text, 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Dispatch: 3907 x 1 x 1 groups of 256", 3874354175))
    IO.pure(Unit, Unit{})

def shader_lines(+ui: U32, +bw: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 18.0, "SHADER COMPILER", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 18.0, "gpu-compute-100k.comp", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 18.0, "gfx-ecs-vk.vert gfx-ecs-vk.frag", 3874354175))
    IO.pure(Unit, Unit{})

def interp_lines(+ui: U32, +bw: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 18.0, "BEND INTERPRETER", 1404564991))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 18.0, "bend 2.0.41 - examples ui-demo.bend", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, bw, 18.0, "Tip: Enter in the AI Chat field sends a message", 3874354175))
    IO.pure(Unit, Unit{})

def console_box(+ui: U32, +by: F32, +bw: F32) -> IO(Unit):
  do IO<Unit>:
    Unit <- IO.try(Unit, Ui.console(ui, 308.0, F32.add(by, 44.0), F32.sub(bw, 24.0), 152.0))
    IO.pure(Unit, Unit{})

# Bottom tab content: the console or a summary card for the selected tab.
def bottom_pick(+ui: U32, console: Bool, prof: Bool, shader: Bool, +ms_text: String, +fps_text: String, +bw: F32, +by: F32) -> IO(Unit):
  match console:
    case True{}:
      console_box(ui, by, bw)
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

def bottom_content(+ui: U32, +btab: U32, +ms_text: String, +fps_text: String, +bw: F32, +by: F32) -> IO(Unit):
  bottom_pick(ui, U32.is_eq(btab, 0), U32.is_eq(btab, 1), U32.is_eq(btab, 2), ms_text, fps_text, bw, by)

# Center: 3D viewport with a live overlay, and the bottom tab panel.
def center(+ui: U32, +W: F32, +H: F32, +ed: Editor, +ms_text: String, +fps_text: String) -> IO(Editor):
  match ed:
    case Editor{tab, btab, running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz}:
      do IO<Editor>:
        +vw: F32 = F32.sub(W, 652.0)
        +vh: F32 = F32.sub(H, 276.0)
        +by: F32 = F32.sub(H, 212.0)
        Unit <- IO.try(Unit, Ui.viewport(ui, 296.0, 56.0, vw, vh))
        Unit <- IO.try(Unit, Ui.text(ui, 312.0, 70.0, "VIEWPORT 3D - GPU COMPUTE", 1404564991))
        Unit <- IO.try(Unit, Ui.text(ui, 312.0, 96.0, "frame " ++ U32.show(frames) ++ " - " ++ run_label(running), 3874354175))
        Unit <- dots(96n, ui, 296.0, 56.0, F32.to_u32(vw), F32.to_u32(vh), 0, frames)
        Unit <- IO.try(Unit, Ui.panel_begin(ui, 296.0, by, vw, 204.0, 337125119))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        +b0: U32 <- IO.try(U32, Ui.layout_tab(ui, 304.0, 28.0, "Terminal - Console", bool_to_u32(U32.is_eq(btab, 0))))
        +b1: U32 <- IO.try(U32, Ui.layout_tab(ui, 208.0, 28.0, "GPU Profiler", bool_to_u32(U32.is_eq(btab, 1))))
        +b2: U32 <- IO.try(U32, Ui.layout_tab(ui, 256.0, 28.0, "Shader Compiler", bool_to_u32(U32.is_eq(btab, 2))))
        +b3: U32 <- IO.try(U32, Ui.layout_tab(ui, 272.0, 28.0, "Bend Interpreter", bool_to_u32(U32.is_eq(btab, 3))))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        Unit <- bottom_content(ui, btab, ms_text, fps_text, vw, by)
        Unit <- IO.try(Unit, Ui.panel_end(ui))
        IO.pure(Editor, Editor{tab, pick_btab(b0, b1, b2, b3, btab), running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz})

def inspector_panel(+ui: U32, +ed: Editor) -> IO(Editor):
  match ed:
    case Editor{tab, btab, running, frames, fmt, model, color, gx, gy, gz, noise, px, py, pz, rx, ry, rz}:
      do IO<Editor>:
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "INSPECTOR", 1404564991))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Particle Count", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 22.0, "1000000", 3874354175))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Particle Format", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 22.0, "UVEC2 8 BYTES", 3874354175))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Memory Usage", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 22.0, "8.0 MB SSBO", 3874354175))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Format", 2594881023))
        +fmt2: U32 <- IO.try(U32, Ui.layout_dropdown(ui, 316.0, 26.0, "Format", "UVEC2\nVEC4", fmt))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Physics Model", 2594881023))
        +model2: U32 <- IO.try(U32, Ui.layout_dropdown(ui, 316.0, 26.0, "Model", "Gravity\nSPH\nBoids", model))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Color Mode", 2594881023))
        +color2: U32 <- IO.try(U32, Ui.layout_dropdown(ui, 316.0, 26.0, "Mode", "Speed\nDensity\nDepth", color))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Gravity", 2594881023))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 100.0, 18.0, "X", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 100.0, 18.0, "Y", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 100.0, 18.0, "Z", 2594881023))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        +gx2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 100.0, 26.0, "gravity x", gx))
        +gy2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 100.0, 26.0, "gravity y", gy))
        +gz2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 100.0, 26.0, "gravity z", gz))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Noise Force", 2594881023))
        +noise2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 316.0, 26.0, "noise", noise))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "CAMERA 3D", 1404564991))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Position", 2594881023))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 100.0, 18.0, "X", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 100.0, 18.0, "Y", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 100.0, 18.0, "Z", 2594881023))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        +px2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 100.0, 26.0, "pos x", px))
        +py2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 100.0, 26.0, "pos y", py))
        +pz2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 100.0, 26.0, "pos z", pz))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Rotation", 2594881023))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 100.0, 18.0, "X", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 100.0, 18.0, "Y", 2594881023))
        Unit <- IO.try(Unit, Ui.layout_text(ui, 100.0, 18.0, "Z", 2594881023))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        Unit <- IO.try(Unit, Ui.row_begin(ui))
        +rx2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 100.0, 26.0, "rot x", rx))
        +ry2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 100.0, 26.0, "rot y", ry))
        +rz2: F32 <- IO.try(F32, Ui.layout_input_f32(ui, 100.0, 26.0, "rot z", rz))
        Unit <- IO.try(Unit, Ui.row_end(ui))
        IO.pure(Editor, Editor{tab, btab, running, frames, fmt2, model2, color2, gx2, gy2, gz2, noise2, px2, py2, pz2, rx2, ry2, rz2})

def diagnostics_panel(+ui: U32, +W: F32, +ed: Editor, +ms_text: String, +fps_text: String) -> IO(Editor):
  do IO<Editor>:
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "DIAGNOSTICS", 1404564991))
    Unit <- IO.try(Unit, Ui.inspector(ui, F32.sub(W, 336.0), 92.0))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 232.0, "", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Frame: " ++ U32.show(ed_frames(ed)), 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Frame time: " ++ ms_text, 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Frame rate: " ++ fps_text, 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Backend: auto select", 3874354175))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 18.0, "Status: " ++ run_label(ed_running(ed)), 3874354175))
    IO.pure(Editor, ed)

# Reads the committed buffer (draft = 0) or the live draft (draft = 1) into a String.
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
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 20.0, "AI CHAT", 1404564991))
    Unit <- IO.try(Unit, Ui.console(ui, F32.sub(W, 340.0), 92.0, 316.0, 260.0))
    Unit <- IO.try(Unit, Ui.layout_text(ui, 316.0, 268.0, "", 3874354175))
    Unit <- IO.try(Unit, Ui.row_begin(ui))
    +committed: U32 <- IO.try(U32, Ui.layout_input_text(ui, 236.0, 30.0, "Message", ""))
    +clicked: U32 <- IO.try(U32, Ui.layout_button(ui, 72.0, 30.0, "Send"))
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
def right_panel(+ui: U32, +W: F32, +H: F32, +ed: Editor, +ms_text: String, +fps_text: String) -> IO(Editor):
  do IO<Editor>:
    Unit <- IO.try(Unit, Ui.panel_begin(ui, F32.sub(W, 348.0), 56.0, 340.0, F32.sub(H, 64.0), 455092479))
    +next: Editor <- right_content(ui, W, ed, ms_text, fps_text)
    Unit <- IO.try(Unit, Ui.panel_end(ui))
    IO.pure(Editor, next)

def draw_frame(+ui: U32, +W: F32, +H: F32, +dt: F32, +ed: Editor) -> IO(Editor):
  do IO<Editor>:
    +ms: F32 = F32.mul(dt, 1000.0)
    +ms_text: String = U32.show(F32.to_u32(ms)) ++ " ms"
    +fps_text: String = U32.show(F32.to_u32(F32.div(1000.0, F32.add(ms, 0.001)))) ++ " FPS"
    Unit <- IO.try(Unit, Ui.panel(ui, 0.0, 0.0, W, H, 252843775))
    +e1: Editor <- top_bar(ui, W, ed, ms_text, fps_text)
    Unit <- left_panel(ui, H)
    +e2: Editor <- center(ui, W, H, e1, ms_text, fps_text)
    +e3: Editor <- right_panel(ui, W, H, e2, ms_text, fps_text)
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
    IO.print("bend-SDK v2.0.0 editor: close the window to exit")
    Unit <- IO.try(Unit, Ui.log(ui, "bend-SDK v2.0.0 editor started"))
    Unit <- IO.try(Unit, Ui.log(ui, "Immediate UI initialized"))
    Unit <- IO.try(Unit, Ui.log(ui, "3D viewport ready"))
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
