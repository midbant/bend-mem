import Base

def init(window: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def begin(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def panel(ui: U32, x: F32, y: F32, width: F32, height: F32, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def viewport(ui: U32, x: F32, y: F32, width: F32, height: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def text(ui: U32, x: F32, y: F32, value: String, rgba: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "../native/ui.c"

def button(ui: U32, x: F32, y: F32, width: F32, height: F32, label: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def tab(ui: U32, x: F32, y: F32, width: F32, height: F32, label: String, active: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/ui.c"

def end(ui: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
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
