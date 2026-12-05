# Use Yuki with CMake and C++

Yuki can compile exported functions into object files that link into your C++ target. The `yuki_add_sources` CMake function recompiles a `.yuki` file when it changes and links in the Yuki runtime for you.

## Add Yuki to your project

Add this repository to your CMake build and include its helper:

```cmake
add_subdirectory(external/Yuki-Lang)
include(external/Yuki-Lang/cmake/Yuki.cmake)

add_executable(my_app main.cpp)
yuki_add_sources(my_app src/math.yuki)
```

`yukic` and `yuki_runtime` are built along with the rest of your project. Put Clang on your `PATH`; `yukic` uses it to create object files.

## Export a function

In `src/math.yuki`:

```yuki
export function add(a: i32, b: i32) -> i32
    return a + b
end
```

Then call it from C++ with a C linkage declaration:

```cpp
extern "C" int add(int a, int b);

int main() {
    return add(20, 22) == 42 ? 0 : 1;
}
```

Exported Yuki functions keep the names you give them, so use that name in your C++ declaration. Make sure the parameter and return types match. The CMake helper compiles your files, but doesn't generate C++ headers yet.
