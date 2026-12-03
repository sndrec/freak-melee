// MSVC CRT names used by the client, mapped to glibc. Force-included on non-Windows builds.
#ifndef FREAK_MELEE_LINUX_MSVC_CRT_H
#define FREAK_MELEE_LINUX_MSVC_CRT_H
#ifndef _WIN32

#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include <errno.h>
#include <stdarg.h>
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <wchar.h>
#include <wctype.h>
#if defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

// MSVC declaration specifiers. Generated script and fighter modules mark their
// entry points __declspec(dllexport) __cdecl; on ELF that is default visibility.
#ifndef __declspec
#define __declspec(spec) FM_DECLSPEC_##spec
#define FM_DECLSPEC_dllexport __attribute__((visibility("default")))
#define FM_DECLSPEC_dllimport
#define FM_DECLSPEC_noreturn __attribute__((noreturn))
#define FM_DECLSPEC_selectany __attribute__((weak))
#define FM_DECLSPEC_thread __thread
#define FM_DECLSPEC_align(n) __attribute__((aligned(n)))
#endif
#ifndef __cdecl
#define __cdecl
#endif

typedef int errno_t;
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _wcsicmp wcscasecmp
#define _wcsnicmp wcsncasecmp
#define _strdup strdup
#define _fseeki64 fseeko
#define _ftelli64 ftello
#define _fileno fileno
#define _unlink unlink
#define _WRITE_ABORT_MSG 1
#define _CALL_REPORTFAULT 2

static inline void* _aligned_malloc(size_t size, size_t alignment)
{
    void* p = NULL;
    if (alignment < sizeof(void*)) alignment = sizeof(void*);
    return posix_memalign(&p, alignment, size) == 0 ? p : NULL;
}
static inline void _aligned_free(void* p) { free(p); }
static inline unsigned _set_abort_behavior(unsigned flags, unsigned mask) { (void) flags; (void) mask; return 0; }
static inline int rand_s(unsigned int* out)
{
    return getrandom(out, sizeof(*out), 0) == (ssize_t) sizeof(*out) ? 0 : EIO;
}
static inline int _mkdir(const char* path) { return mkdir(path, 0755); }

static inline FILE* _wfopen(const wchar_t* path, const wchar_t* mode)
{
    char p[4096], m[16];
    if (wcstombs(p, path, sizeof(p)) == (size_t) -1 || wcstombs(m, mode, sizeof(m)) == (size_t) -1) return NULL;
    for (char* c = p; *c; ++c) if (*c == '\\') *c = '/';
    return fopen(p, m);
}
#ifdef __cplusplus
static inline FILE* _wfopen(const char* path, const wchar_t* mode)
{
    char m[16];
    if (wcstombs(m, mode, sizeof(m)) == (size_t) -1) return NULL;
    return fopen(path, m);
}
#endif
static inline errno_t _wfopen_s(FILE** out, const wchar_t* path, const wchar_t* mode)
{
    *out = _wfopen(path, mode);
    return *out ? 0 : errno;
}


#define SecureZeroMemory(p, n) explicit_bzero((p), (n))
#define ZeroMemory(p, n) memset((p), 0, (n))
#define CopyMemory(d, s, n) memcpy((d), (s), (n))

static inline errno_t localtime_s(struct tm* out, const time_t* t)
{
    return localtime_r(t, out) ? 0 : EINVAL;
}

// MSVC wide printf: %s/%c take wide arguments, %hs/%hc narrow; glibc is the opposite.
static inline wchar_t* fmwin_wide_format(const wchar_t* fmt)
{
    size_t n = wcslen(fmt);
    wchar_t* out = (wchar_t*) malloc((n * 2 + 1) * sizeof(wchar_t));
    size_t j = 0;
    for (size_t i = 0; i < n; ++i) {
        out[j++] = fmt[i];
        if (fmt[i] != L'%') continue;
        if (fmt[i + 1] == L'%') { out[j++] = L'%'; ++i; continue; }
        // copy flags/width/precision
        size_t k = i + 1;
        while (fmt[k] && wcschr(L"-+ #0123456789.*", fmt[k])) out[j++] = fmt[k++];
        if (fmt[k] == L'h' && (fmt[k + 1] == L's' || fmt[k + 1] == L'c')) { out[j++] = fmt[k + 1]; k += 2; }
        else if (fmt[k] == L's' || fmt[k] == L'c') { out[j++] = L'l'; out[j++] = fmt[k++]; }
        i = k - 1;
    }
    out[j] = 0;
    return out;
}
static inline int fmwin_vswprintf_s(wchar_t* buf, size_t cap, const wchar_t* fmt, va_list ap)
{
    wchar_t* f = fmwin_wide_format(fmt);
    int r = vswprintf(buf, cap, f, ap);
    free(f);
    if (r < 0 && cap) buf[0] = 0;
    return r;
}
static inline int fmwin_swprintf_s(wchar_t* buf, size_t cap, const wchar_t* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = fmwin_vswprintf_s(buf, cap, fmt, ap);
    va_end(ap);
    return r;
}

#ifdef __cplusplus
}
template <size_t N> static inline int swprintf_s(wchar_t (&buf)[N], const wchar_t* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = fmwin_vswprintf_s(buf, N, fmt, ap);
    va_end(ap);
    return r;
}
static inline int swprintf_s(wchar_t* buf, size_t cap, const wchar_t* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = fmwin_vswprintf_s(buf, cap, fmt, ap);
    va_end(ap);
    return r;
}
template <size_t N> static inline errno_t wcscpy_s(wchar_t (&dst)[N], const wchar_t* src)
{
    if (wcslen(src) >= N) { dst[0] = 0; return ERANGE; }
    wcscpy(dst, src);
    return 0;
}
#else
#define swprintf_s fmwin_swprintf_s
#endif
#endif
// The MSVC CRT can switch its libm to FMA3 code paths. glibc has no such
// switch (and the simulation uses core-math anyway), so report it as off.
static inline int _get_FMA3_enable(void) { return 0; }
static inline int _set_FMA3_enable(int flag) { (void) flag; return 0; }
#endif
