import Base
import ../src/buffer.bend as Buffer

def expect_failure_u32(result: Result<&1, &1, U32 & String, U32>) -> IO(Unit):
  match result:
    case Fail{error}:
      IO.pure(Unit, Unit{})
    case Done{value}:
      IO.die(Unit, 1, "expected buffer operation to fail")

def expect_failure_unit(result: Result<&1, &1, U32 & String, Unit>) -> IO(Unit):
  match result:
    case Fail{error}:
      IO.pure(Unit, Unit{})
    case Done{value}:
      IO.die(Unit, 1, "expected buffer operation to fail")

def expect_failure_f32(result: Result<&1, &1, U32 & String, F32>) -> IO(Unit):
  match result:
    case Fail{error}:
      IO.pure(Unit, Unit{})
    case Done{value}:
      IO.die(Unit, 1, "expected typed float operation to fail")

def check_equal_f32_result(equal: Bool) -> IO(Unit):
  match equal:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      IO.die(Unit, 1, "buffer float mismatch")

def check_equal_f32(actual: F32, expected: F32) -> IO(Unit):
  check_equal_f32_result(F32.is_eq(actual, expected))

def check_equal_result(equal: Bool) -> IO(Unit):
  match equal:
    case True{}:
      IO.pure(Unit, Unit{})
    case False{}:
      IO.die(Unit, 1, "buffer word mismatch")

def check_equal(actual: U32, expected: U32) -> IO(Unit):
  check_equal_result(U32.is_eq(actual, expected))

def main() -> IO(Unit):
  do IO<Unit>:
    bad : Result<&1, &1, U32 & String, U32> <- Buffer.create(Buffer.BufferU32{}, 0)
    Unit <- expect_failure_u32(bad)
    +u32 : U32 <- IO.try(U32, Buffer.create(Buffer.BufferU32{}, 4))
    Unit <- IO.try(Unit, Buffer.write_word(u32, 0, 123))
    value : U32 <- IO.try(U32, Buffer.read_word(u32, 0))
    Unit <- check_equal(value, 123)
    bad_index : Result<&1, &1, U32 & String, U32> <- Buffer.read_word(u32, 4)
    Unit <- expect_failure_u32(bad_index)
    Unit <- IO.try(Unit, Buffer.destroy(u32))
    stale : Result<&1, &1, U32 & String, U32> <- Buffer.read_word(u32, 0)
    Unit <- expect_failure_u32(stale)
    +f32 : U32 <- IO.try(U32, Buffer.create(Buffer.BufferF32{}, 2))
    +vec3 : U32 <- IO.try(U32, Buffer.create(Buffer.BufferVec3{}, 2))
    +mat4 : U32 <- IO.try(U32, Buffer.create(Buffer.BufferMat4{}, 1))
    Unit <- IO.try(Unit, Buffer.write_word(f32, 1, 1065353216))
    fvalue : U32 <- IO.try(U32, Buffer.read_word(f32, 1))
    Unit <- check_equal(fvalue, 1065353216)
    Unit <- IO.try(Unit, Buffer.write_word(vec3, 2, 7))
    vvalue : U32 <- IO.try(U32, Buffer.read_word(vec3, 2))
    Unit <- check_equal(vvalue, 7)
    Unit <- IO.try(Unit, Buffer.write_word(mat4, 15, 9))
    mvalue : U32 <- IO.try(U32, Buffer.read_word(mat4, 15))
    Unit <- check_equal(mvalue, 9)
    +f32_typed : U32 <- IO.try(U32, Buffer.create(Buffer.BufferF32{}, 2))
    Unit <- IO.try(Unit, Buffer.write_f32(f32_typed, 1, 1.5))
    typed_float : F32 <- IO.try(F32, Buffer.read_f32(f32_typed, 1))
    Unit <- check_equal_f32(typed_float, 1.5)
    bad_f32_index : Result<&1, &1, U32 & String, F32> <- Buffer.read_f32(f32_typed, 2)
    Unit <- expect_failure_f32(bad_f32_index)
    bad_f32_kind : Result<&1, &1, U32 & String, F32> <- Buffer.read_f32(vec3, 0)
    Unit <- expect_failure_f32(bad_f32_kind)
    Unit <- IO.try(Unit, Buffer.destroy(f32_typed))
    Unit <- IO.try(Unit, Buffer.write_vec3_component(vec3, 1, 2, 2.5))
    vec3_float : F32 <- IO.try(F32, Buffer.read_vec3_component(vec3, 1, 2))
    Unit <- check_equal_f32(vec3_float, 2.5)
    bad_vec3_component : Result<&1, &1, U32 & String, F32> <- Buffer.read_vec3_component(vec3, 0, 3)
    Unit <- expect_failure_f32(bad_vec3_component)
    Unit <- IO.try(Unit, Buffer.write_mat4_component(mat4, 0, 15, 3.25))
    mat4_float : F32 <- IO.try(F32, Buffer.read_mat4_component(mat4, 0, 15))
    Unit <- check_equal_f32(mat4_float, 3.25)
    bad_mat4_component : Result<&1, &1, U32 & String, F32> <- Buffer.read_mat4_component(mat4, 0, 16)
    Unit <- expect_failure_f32(bad_mat4_component)
    +uvec2 : U32 <- IO.try(U32, Buffer.create(Buffer.BufferUVec2{}, 3))
    Unit <- IO.try(Unit, Buffer.write_word(uvec2, 5, 42))
    uvec2_value : U32 <- IO.try(U32, Buffer.read_word(uvec2, 5))
    Unit <- check_equal(uvec2_value, 42)
    bad_uvec2_index : Result<&1, &1, U32 & String, U32> <- Buffer.read_word(uvec2, 6)
    Unit <- expect_failure_u32(bad_uvec2_index)
    Unit <- IO.try(Unit, Buffer.destroy(uvec2))
    Unit <- IO.try(Unit, Buffer.destroy(f32))
    Unit <- IO.try(Unit, Buffer.destroy(vec3))
    Unit <- IO.try(Unit, Buffer.destroy(mat4))
    IO.pure(Unit, Unit{})
