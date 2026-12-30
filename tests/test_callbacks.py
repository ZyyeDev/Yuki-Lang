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
    if got != ["42", "21", "4", "6", "2.750000", "9"]:
        sys.exit(f"unexpected C/Yuki roundtrip: {got}")

    bad_programs = [
        ("var f: function(i32) -> i64 = identity", "callback initializer"),
        ("var f: function() -> i32 = identity", "callback initializer"),
        ("var f: function(i32) -> i32 = 123", "callback initializer"),
        ("var f = identity\n    f = wrong", "callback assignment"),
        ("var f = identity\n    f()", "wrong number"),
        ("var f = identity\n    f(false)", "type mismatch in call argument"),
        ("var f = identity\n    var bad = f + 1", "callback value is not valid here"),
        ("install(wrong)", "type mismatch in call argument"),
    ]
    prelude = """extern install(f: function(i32) -> i32): void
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

print("ok: native register/fire, context, C callback return and signature checks")
