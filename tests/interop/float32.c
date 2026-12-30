#include <stdint.h>

typedef struct {
    int32_t count;
    float scale;
    float *values;
    int32_t *flags;
    double wide;
} Buffer;

typedef float (*scalar_fn)(float, float);
typedef float (*buffer_fn)(Buffer *, float);

float apply_f32(scalar_fn fn, float a, float b) {
    return fn(a, b);
}

float native_add_f32(float a, float b) {
    return a + b;
}

scalar_fn get_native_f32(void) {
    return native_add_f32;
}

Buffer *get_buffer(void) {
    static float values[] = {1.25f, 2.5f, -3.75f, 9.0f};
    static int32_t flags[] = {7, 0, 8, 9};
    static Buffer buffer = {4, 1.5f, values, flags, 7.25};
    return &buffer;
}

float apply_buffer(buffer_fn fn, Buffer *buffer, float n) {
    return fn(buffer, n);
}

int32_t check_buffer(Buffer *b) {
    return b->count == 4 && b->scale == 2.0f && b->wide == 2.0 &&
           b->values[0] == 1.25f && b->values[1] == 5.0f &&
           b->values[2] == -1.75f && b->values[3] == 9.0f &&
           b->flags[0] == 7 && b->flags[1] == 5 &&
           b->flags[2] == 8 && b->flags[3] == 9;
}
