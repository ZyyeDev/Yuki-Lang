# <img src="assets/yuki-logo.png" alt="Yuki Logo" width="60" height="60"/> Yuki

*A language with C++ low-level control, designed for speed and Lua syntax.*

![](https://img.shields.io/badge/version-0.1.0-blue)![](https://img.shields.io/badge/license-MIT-green)![](https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20macOS-lightgrey)

---

### About

Yuki is a compiled programming language that tries giving you:

- **C++ level control**
- **High performance**
- **Lua like syntax**

I made this language because I didn't want to have a stroke every time I had to read or write C++ or Rust, and, most importantly, I wanted to try something new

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

### Tests

```bash
tests/run_tests.sh build/yukic
```

Needs `clang` on your PATH.

---

### Why "Yuki"?

Well, I named this language after my cat, Yuki.

<img src="assets/image.png" alt="My cat starting at the masterpiece of a language he has" width="400"/>

# - My cat starting at the masterpiece of a language he has

---

### License

MIT License - see [LICENSE](LICENSE) for details.
