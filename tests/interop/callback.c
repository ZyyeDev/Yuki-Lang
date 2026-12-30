#include <stdint.h>

typedef int32_t (*tick_fn)(int32_t *, int32_t);
typedef int32_t (*unary_fn)(int32_t);
static tick_fn tick;

void set_tick(tick_fn fn) { tick = fn; }
int32_t fire_tick(int32_t *ctx, int32_t n) { return tick(ctx, n); }
int32_t native_increment(int32_t n) { return n + 1; }
unary_fn native_handler(void) { return native_increment; }

typedef double (*scale_fn)(double);
static double half(double x) { return x * 0.5; }
scale_fn native_scale(void) { return half; }
void notify(void (*callback)(int32_t)) { callback(9); }
