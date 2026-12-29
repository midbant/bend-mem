import Base

type BufferKind is Data:
  BufferU32{}
  BufferF32{}
  BufferVec3{}
  BufferMat4{}
  BufferUVec2{}

def create(kind: BufferKind, count: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./buffer.c"

def read_word(handle: U32, component_index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./buffer.c"

def write_word(handle: U32, component_index: U32, value: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./buffer.c"

def read_f32(handle: U32, element_index: U32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "./buffer.c"

def write_f32(handle: U32, element_index: U32, value: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./buffer.c"

def read_vec3_component(handle: U32, element_index: U32, component_index: U32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "./buffer.c"

def write_vec3_component(handle: U32, element_index: U32, component_index: U32, value: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./buffer.c"

def read_mat4_component(handle: U32, element_index: U32, component_index: U32) -> IO(Result<&1, &1, U32 & String, F32>):
  import "./buffer.c"

def write_mat4_component(handle: U32, element_index: U32, component_index: U32, value: F32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./buffer.c"

def copy(destination: U32, source: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./buffer.c"

def destroy(handle: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./buffer.c"
