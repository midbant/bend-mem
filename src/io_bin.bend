import Base

def file_read_into_arena(path: String, arena: U32, offset: U32, capacity: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_bin.c"

def file_write_buffer(path: String, buffer: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_bin.c"

def binary_read_into_arena(path: String, arena: U32, offset: U32, capacity: U32, magic: U32, version: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_bin.c"

def binary_write_buffer(path: String, buffer: U32, magic: U32, version: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../native/io_bin.c"
