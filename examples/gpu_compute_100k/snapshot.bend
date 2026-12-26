import Base

def buffer_zero(buffer_handle: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../../native/gpu_snapshot.c"

def snapshot_save(gfx_handle: U32, buffer_handle: U32, path: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../../native/gpu_snapshot.c"

def snapshot_load(gfx_handle: U32, buffer_handle: U32, path: String) -> IO(Result<&1, &1, U32 & String, U32>):
  import "../../native/gpu_snapshot.c"
