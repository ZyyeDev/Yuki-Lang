# Function values and C callbacks

A named function can be stored in a var or const, passed as an argument, called indirectly and returned by another function. Function types include their parameter types and return type.

    function add_one(n: i32) -> i32
        return n + 1
    end

    function apply(f: function(i32) -> i32, n: i32) -> i32
        return f(n)
    end

    function main() -> i32
        var f = add_one
        print(apply(f, 41))
        return 0
    end

## Calling C

Extern declarations can accept or return a function value. For example:

    extern register_handler(cb: function(ptr i32, i32) -> i32): void

    function handle(ctx: ptr i32, n: i32) -> i32
        ctx.value = n
        return n * 2
    end

The matching C declaration is:

    #include <stdint.h>
    void register_handler(int32_t (*cb)(int32_t *, int32_t));

Pass handle, not address handle. The signatures must match. Extern-only binding files can also be imported with include("bindings.yuki").

The [interop fixture](../tests/interop/callback.yuki) tests C registration and invocation, a mutable context pointer, function pointers returned from C and void/floating point callback types. Run it with clang on PATH:

    python tests/test_callbacks.py path/to/yukic

Use non-null function pointers and the default C calling convention. Named functions don't capture locals. If a callback keeps a context pointer, its storage must remain valid while the callback can run. Calling conventions beyond the native C ABI, automatic thread handoff, exception translation across C, capturing closures, and function fields in structs aren't supported by this feature.
