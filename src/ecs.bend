import Base

def create_world() -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def flush_world(world: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./ecs.c"

def destroy_world(world: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./ecs.c"

def spawn(world: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def despawn(world: U32, entity: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./ecs.c"

def is_alive(world: U32, entity: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def slot(world: U32, entity: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def attach(world: U32, entity: U32, comp_id: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def detach(world: U32, entity: U32, comp_id: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./ecs.c"

def has(world: U32, entity: U32, comp_id: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def query_next(world: U32, start_slot: U32, req_lo: U32, req_hi: U32, exc_lo: U32, exc_hi: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def world_snapshot(world: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def world_restore(world: U32, snapshot_handle: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./ecs.c"

def snapshot_destroy(snapshot_handle: U32) -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./ecs.c"

def query_tags(world: U32, start_slot: U32, req_lo: U32, req_hi: U32, exc_lo: U32, exc_hi: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def set_tags(world: U32, entity: U32, tags_lo: U32, tags_hi: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def sort_renderables(world: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def emit_event(world: U32, kind: U32, payload: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def read_events(index: U32, clear_after: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"
def snapshot_save(world: U32, path_handle: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def snapshot_load(world: U32, path_handle: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def batch_query_tags(world: U32, start_slot: U32, req_lo: U32, req_hi: U32, exc_lo: U32, exc_hi: U32, max_out: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def batch_set_tags(world: U32, start_slot: U32, count: U32, tags_lo: U32, tags_hi: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def batch_integrate(world: U32, pos_buf: U32, vel_buf: U32, count: U32, dt: F32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def spatial_grid_clear() -> IO(Result<&1, &1, U32 & String, Unit>):
  import "./ecs.c"

def spatial_grid_insert(slot: U32, cx: U32, cy: U32, cz: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"

def spatial_grid_query(cx: U32, cy: U32, cz: U32, index: U32) -> IO(Result<&1, &1, U32 & String, U32>):
  import "./ecs.c"
