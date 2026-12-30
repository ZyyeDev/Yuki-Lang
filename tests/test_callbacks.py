"""Build an actual C host and a Yuki guest. Requires clang on PATH."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
compiler = Path(sys.argv[1]).resolve()
fixture = root / "tests" / "interop"

with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    obj = tmp / "guest.o"
    exe = tmp / ("interop.exe" if os.name == "nt" else "interop")
    subprocess.run([compiler, "--emit-obj", fixture / "callback.yuki", "-o", obj], check=True)
    subprocess.run(["clang", obj, fixture / "callback.c", "-o", exe], check=True)
    got = subprocess.check_output([exe], text=True, timeout=10).splitlines()
    if got != ["42", "21", "4", "6", "2.750000", "9",
               "12", "2.000000", "22", "36", "34", "3.000000", "44", "81"]:
        sys.exit(f"unexpected C/Yuki roundtrip: {got}")

    subprocess.run([compiler, "--emit-obj", fixture / "float32.yuki", "-o", obj], check=True)
    math_lib = [] if os.name == "nt" else ["-lm"]
    subprocess.run(["clang", obj, fixture / "float32.c", "-o", exe, *math_lib], check=True)
    got = subprocess.check_output([exe], text=True, timeout=10).splitlines()
    if got != ["3.750000", "3.500000", "3.500000", "1.250000", "3.250000", "1", "1"]:
        sys.exit(f"unexpected f32 C/Yuki roundtrip: {got}")

    bad_programs = [
        ("var f: function(i32) -> i64 = identity", "callback initializer"),
        ("var f: function() -> i32 = identity", "callback initializer"),
        ("var f: function(i32) -> i32 = 123", "callback initializer"),
        ("var f = identity\n    f = wrong", "callback assignment"),
        ("var f = identity\n    f()", "wrong number"),
        ("var f = identity\n    f(false)", "type mismatch in call argument"),
        ("var f = identity\n    var bad = f + 1", "callback value is not valid here"),
        ("install(wrong)", "type mismatch in call argument"),
        ("var p: ptr Missing = null", "unknown struct"),
        ("var a = Other{1}\n    var p: ptr State = address a", "pointer initializer"),
        ("var a = State{1}\n    var b = Other{1}\n    var p = address a\n    p = address b", "pointer assignment"),
        ("var a = Other{1}\n    take_state(address a)", "type mismatch in call argument"),
        ("use_state(wrong_state)", "type mismatch in call argument"),
        ("var a = State{1}\n    var p = address a\n    print(p.missing)", "unknown field"),
        ("var a = State{1}\n    var p = address a\n    p.missing = 2", "unknown field"),
        ("var a = State{1}\n    var p = address a\n    p.count = false", "field type mismatch"),
        ("var a = State{false}", "field type mismatch"),
        ("var a: State = Other{1}", "struct initializer type mismatch"),
        ("var a = State{1}\n    a = Other{2}", "struct assignment type mismatch"),
        ("var a: i32 = 1\n    var p = address a\n    print(p.missing)", "scalar pointer"),
        ("var a: i32 = 1\n    var p: ptr i64 = address a", "pointer initializer"),
        ("var p: ptr State = null\n    var q: ptr Other = null\n    print(p == q)", "invalid pointer comparison"),
        ("var x: f32 = \"abc\"", "initializer type mismatch"),
        ("var x = f32(\"abc\")", "invalid numeric cast"),
        ("install_f32(wrong)", "type mismatch in call argument"),
        ("use_f32(false)", "type mismatch in call argument"),
        ("var d: f64 = 1.0\n    var p: ptr f32 = address d", "pointer initializer"),
        ("var x: f32 = 1.0\n    var p = address x\n    print(p[f32(0)])", "index must be an integer"),
        ("var x: f32 = 1.0\n    var p = address x\n    var q = p + f32(1)", "pointer offset requires an integer index"),
        ("var x: f32 = 1.0\n    var p = address x\n    p[0] = \"abc\"", "indexed assignment type mismatch"),
        ("var x: f32 = 1.0\n    print(x[0])", "indexing requires an array or pointer"),
        ("var xs: array f32 = [1.0]", "managed f32 arrays are not supported"),
    ]
    prelude = """struct State
    count: i32
end
struct Other
    count: i32
end
extern install(f: function(i32) -> i32): void
extern install_f32(f: function(f32) -> f32): void
extern use_f32(x: f32): void
extern use_state(f: function(ptr State) -> ptr State): void
extern take_state(p: ptr State): void
function wrong_state(p: ptr Other) -> ptr Other
    return p
end
function identity(x: i32) -> i32
    return x
end
function wrong(x: f64) -> f64
    return x
end
"""
    for body, diagnostic in bad_programs:
        source = tmp / "bad.yuki"
        source.write_text(prelude + f"function main() -> i32\n    {body}\n    return 0\nend\n")
        result = subprocess.run([compiler, source, "-o", tmp / "bad.ll"], capture_output=True, text=True)
        if result.returncode == 0 or diagnostic not in result.stderr:
            sys.exit(f"expected {diagnostic!r}, got: {result.stderr}")

    source = tmp / "bad_return.yuki"
    source.write_text(prelude + "function bad(p: ptr Other) -> ptr State\n    return p\nend\n")
    result = subprocess.run([compiler, source, "-o", tmp / "bad.ll"], capture_output=True, text=True)
    if result.returncode == 0 or "pointer return type mismatch" not in result.stderr:
        sys.exit(f"expected mismatched pointer return error, got: {result.stderr}")

print("ok: native callbacks, typed struct contexts, f32 ABI and signature checks")
