import Base

def init(window: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def init_with_gfx(window: U32, gfx: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def set_font(ui: U32, path: String, pixel_size: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def measure_text_width(ui: U32, value: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def measure_text_height(ui: U32, value: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def begin(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def panel(ui: U32, x: F32, y: F32, width: F32, height: F32, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def panel_begin(ui: U32, x: F32, y: F32, width: F32, height: F32, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def panel_end(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def viewport(ui: U32, x: F32, y: F32, width: F32, height: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def text(ui: U32, x: F32, y: F32, value: String, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def text_styled(ui: U32, x: F32, y: F32, value: String, style: U32, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def measure_text_styled_width(ui: U32, value: String, style: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def measure_text_styled_height(ui: U32, value: String, style: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def button(ui: U32, x: F32, y: F32, width: F32, height: F32, label: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def checkbox(ui: U32, x: F32, y: F32, label: String, checked: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def slider_f32(ui: U32, x: F32, y: F32, width: F32, height: F32, value: F32, minimum: F32, maximum: F32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "../native/ui.c"

def progress_bar(ui: U32, x: F32, y: F32, width: F32, height: F32, value: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def tab(ui: U32, x: F32, y: F32, width: F32, height: F32, label: String, active: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def layout_button(ui: U32, width: F32, height: F32, label: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def end(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def needs_redraw(ui: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def wait_events(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def should_close(ui: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def shutdown(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def width(ui: U32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "../native/ui.c"

def height(ui: U32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "../native/ui.c"

def log(ui: U32, value: String) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def console(ui: U32, x: F32, y: F32, width: F32, height: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def inspector(ui: U32, x: F32, y: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def inspector_bind(ui: U32, arena: U32, buffer: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def hex_u32(ui: U32, x: F32, y: F32, label: String, value: U32, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def row_begin(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def row_end(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def same_line(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def input_text(ui: U32, x: F32, y: F32, width: F32, height: F32, label: String, value: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def input_text_byte(ui: U32, index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def input_f32(ui: U32, x: F32, y: F32, width: F32, height: F32, label: String, value: F32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "../native/ui.c"

def layout_input_f32(ui: U32, width: F32, height: F32, label: String, value: F32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "../native/ui.c"

def dropdown(ui: U32, x: F32, y: F32, width: F32, height: F32, label: String, items: String, selected: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def layout_dropdown(ui: U32, width: F32, height: F32, label: String, items: String, selected: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def layout_text(ui: U32, width: F32, height: F32, value: String, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def layout_tab(ui: U32, width: F32, height: F32, label: String, active: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def layout_input_text(ui: U32, width: F32, height: F32, label: String, value: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def input_text_draft_byte(ui: U32, index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def splitter(ui: U32, key: U32, x: F32, y: F32, width: F32, height: F32, vertical: U32, initial: F32, minimum: F32, maximum: F32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "../native/ui.c"
