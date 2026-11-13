# <img src="assets/yuki-logo.png" width="32" height="32" alt="Yuki Logo" style="vertical-align: middle;"> Yuki

*A language with C++ low-level control, Rust speed, and Lua syntax.*

![](https://img.shields.io/badge/version-0.1.0-blue)![](https://img.shields.io/badge/license-MIT-green)![](https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20macOS-lightgrey)

---

### About

Yuki is a compiled programming language that tries giving you:

- **C++-level control**
- **Rust-level performance**
- **Lua-like syntax**

---

### Quick Example

```yuki
-- comments start with two dashes
function fib(n: i32) -> i32
    if n <= 1
        return n
    end
    return fib(n - 1) + fib(n - 2)
end

function main() -> i32
    result = fib(10)
    print(result)
    return 0
end
```

---

### Building

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Requires:

- CMake 3.20+
- C++20 compiler (MSVC, GCC, Clang)
- Clang (for linking the generated IR)

---

### Usage

```bash
# Emit LLVM IR
./yukic examples/hello.yuki

# Build executable
./yukic build examples/hello.yuki -o hello

# Build and run
./yukic run examples/hello.yuki

# Emit object file
./yukic --emit-obj examples/hello.yuki
```

---

### Language Features (WIP)

- [x] Functions with parameters and return types
- [x] Integers (`i32`)
- [x] Basic arithmetic (`+`, `-`, `*`, `/`)
- [x] Variables and assignment
- [x] Return statements
- [x] Function calls
- [x] Built-in `print` function
- [x] `if` / `else`
- [x] Comparisons (`<`, `<=`, `>`, `>=`, `==`, `!=`)
- [x] `void` functions
- [ ] Loops (`while`, `for`)
- [ ] Boolean type (comparisons exist, but there is no `bool` you can declare yet)
- [ ] Strings
- [ ] Arrays/slices
- [ ] Pointers and memory management
- [ ] Structs
- [ ] Modules

---

### Tests

```bash
tests/run_tests.sh build/yukic
```

Needs `clang` on your PATH.

---

### Why "Yuki"?

Well, I named this language after my cat, Yuki.


---

### License

MIT License - see [LICENSE](LICENSE) for details.