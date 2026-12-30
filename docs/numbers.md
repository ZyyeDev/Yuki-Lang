# Numbers and typed buffers

The numeric types are i32 and i64 (signed integers), f32 (single precision) and
f64 (double precision). In C, f32 is float and f64 is double.

Decimal literals and scientific notation such as 0.125 or 1e-6 are f64.
Use a typed variable or a numeric cast for f32:

    var x: f32 = 1.25
    var y = f32(2.5)
    var z = x + y
    print(z)

An arithmetic expression with f64 operands uses f64. Otherwise f32 takes
precedence over the integer types, and i64 takes precedence over i32.
The inferred variable gets the result's type. Comparisons produce bool.

Numeric arguments, return values, variable/field assignments and initializers
convert to the declared numeric type. Explicit casts are i32(expr), i64(expr),
f32(expr) and f64(expr). Float-to-integer conversions truncate towards zero.
Values outside the integer range saturate to the nearest limit; NaN converts to
zero. Conversion to f32 rounds to single precision.

    var a: f32 = 3.75
    var b: i32 = a
    var c = i32(-a)
    print(b)
    print(c)

## Typed pointer indexing

Extern functions can take or return ptr f32. Indexing uses the pointee's size,
rather than treating a float buffer as integers.

    extern get_samples(): ptr f32

    function bump(samples: ptr f32, i: i32) -> f32
        samples[i] = samples[i] + f32(0.5)
        return samples[i]
    end

You can also use samples + i, samples - i, or address samples[i].
ptr i32, ptr i64, ptr f64 and named struct pointers use their matching layouts.
The index or offset must be an integer. These are raw pointers: check bounds,
nullability and lifetime yourself.

For a C callback taking a float, use function(f32) -> f32, not
function(f64) -> f64. Function signatures and pointer types must match.
Managed f32 arrays are not implemented; use a typed pointer for native buffers.

The Yuki build command and CMake helper link the Unix math library automatically.
If you link object files from --emit-obj manually on Linux or macOS, include -lm
for floating-point remainder and math functions.
