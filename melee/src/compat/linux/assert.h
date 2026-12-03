// glibc's <assert.h> declares __assert(const char*, const char*, int), which
// collides with HSD's own __assert(char*, u32, char*) in baselib/debug.h.
// Nothing here calls glibc's __assert (its assert() goes through
// __assert_fail), so hide that one declaration under another name.
// No include guard: <assert.h> is meant to be re-included as NDEBUG changes.
#define __assert fmwin_glibc_assert_unused
#include_next <assert.h>
#undef __assert
