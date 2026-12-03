// Minimal Win32 compatibility layer for building the native client on Linux.
// Header-only; implements only the subset of the API the client uses, mapped
// onto POSIX. Selected via an include path that is added only on non-Windows.
#ifndef FREAK_MELEE_LINUX_WINDOWS_H
#define FREAK_MELEE_LINUX_WINDOWS_H
#ifdef _WIN32
#error "compat/linux/windows.h must not be used on Windows"
#endif

#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include <dirent.h>
#include <dlfcn.h>
#include <link.h>
#include <errno.h>
#include <execinfo.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <ucontext.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

#ifndef O_PATH
#define O_PATH 010000000
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define WINAPI
#define CALLBACK
#define APIENTRY
#define NTAPI
#define WINBASEAPI
#define FMWIN_INLINE static inline

typedef int BOOL;
typedef unsigned char BYTE;
typedef BYTE* PBYTE;
typedef BYTE* PUCHAR;
typedef unsigned char UCHAR;
typedef unsigned short WORD;
typedef unsigned short USHORT;
typedef uint32_t DWORD;
typedef DWORD* LPDWORD;
typedef DWORD* PDWORD;
typedef uint32_t UINT;
typedef uint32_t ULONG;
typedef int32_t LONG;
typedef int64_t LONGLONG;
typedef uint64_t ULONGLONG;
typedef int64_t INT64;
typedef uint64_t UINT64;
typedef uint32_t UINT32;
typedef int32_t INT32;
typedef uintptr_t ULONG_PTR;
typedef uintptr_t DWORD_PTR;
typedef uintptr_t UINT_PTR;
typedef intptr_t LONG_PTR;
typedef intptr_t INT_PTR;
typedef size_t SIZE_T;
typedef void* HANDLE;
typedef HANDLE* PHANDLE;
typedef void* HMODULE;
typedef void* HINSTANCE;
typedef void* HWND;
typedef void* LPVOID;
typedef const void* LPCVOID;
typedef void* PVOID;
typedef char* LPSTR;
typedef const char* LPCSTR;
typedef wchar_t WCHAR;
typedef wchar_t* LPWSTR;
typedef const wchar_t* LPCWSTR;
typedef BOOL* LPBOOL;
typedef long HRESULT;
typedef void* FARPROC;
typedef DWORD LCID;

#define TRUE 1
#define FALSE 0
#define MAX_PATH 260
#define MAXDWORD 0xffffffffu
#define INFINITE 0xffffffffu
#define INVALID_HANDLE_VALUE ((HANDLE) (intptr_t) -1)
#define INVALID_FILE_ATTRIBUTES ((DWORD) -1)
#define INVALID_FILE_SIZE ((DWORD) -1)
#define MAKEWORD(a, b) ((WORD) (((BYTE) (a)) | (((WORD) ((BYTE) (b))) << 8)))
#define SUCCEEDED(hr) ((HRESULT) (hr) >= 0)
#define FAILED(hr) ((HRESULT) (hr) < 0)
#define S_OK ((HRESULT) 0)
#define S_FALSE ((HRESULT) 1)
#define CP_ACP 0
#define CP_UTF8 65001
#define MB_ERR_INVALID_CHARS 0x8
#define WC_ERR_INVALID_CHARS 0x80

// ---- error codes -----------------------------------------------------------
#define ERROR_SUCCESS 0
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_ACCESS_DENIED 5
#define ERROR_NOT_ENOUGH_MEMORY 8
#define ERROR_INVALID_DATA 13
#define ERROR_SHARING_VIOLATION 32
#define ERROR_FILE_EXISTS 80
#define ERROR_INVALID_PARAMETER 87
#define ERROR_MOD_NOT_FOUND 126
#define ERROR_PROC_NOT_FOUND 127
#define ERROR_INSUFFICIENT_BUFFER 122
#define ERROR_NO_MORE_FILES 18
#define ERROR_ALREADY_EXISTS 183
#define ERROR_NOT_ENOUGH_QUOTA 1816
#define ERROR_TIMEOUT 1460
#define ERROR_CANCELLED 1223
#define ERROR_CONNECTION_ABORTED 1236
#define ERROR_INVALID_PASSWORD 86
#define ERROR_BAD_NET_RESP 58

// One per thread for the whole process (defined in fmwin_compat.c), so an error
// set in one translation unit is visible to GetLastError in another.
#ifdef __cplusplus
extern "C" __thread DWORD fmwin_last_error;
#else
extern __thread DWORD fmwin_last_error;
#endif
static inline DWORD* fmwin_last_error_slot(void)
{
    return &fmwin_last_error;
}
FMWIN_INLINE DWORD GetLastError(void) { return *fmwin_last_error_slot(); }
FMWIN_INLINE void SetLastError(DWORD value) { *fmwin_last_error_slot() = value; }

FMWIN_INLINE DWORD fmwin_error_from_errno(int e)
{
    switch (e) {
    case 0: return ERROR_SUCCESS;
    case ENOENT: return ERROR_FILE_NOT_FOUND;
    case ENOTDIR: return ERROR_PATH_NOT_FOUND;
    case EACCES:
    case EPERM:
    case EISDIR:
    case EROFS: return ERROR_ACCESS_DENIED;
    case EEXIST: return ERROR_ALREADY_EXISTS;
    case ENOMEM: return ERROR_NOT_ENOUGH_MEMORY;
    case EINVAL: return ERROR_INVALID_PARAMETER;
    case EBUSY:
    case ETXTBSY: return ERROR_SHARING_VIOLATION;
    case ENAMETOOLONG: return ERROR_INSUFFICIENT_BUFFER;
    default: return ERROR_INVALID_DATA;
    }
}

// ---- UTF conversion ---------------------------------------------------------
// WCHAR is 32-bit wchar_t here, so "wide" strings are UTF-32.
FMWIN_INLINE int MultiByteToWideChar(UINT cp, DWORD flags, const char* in, int in_len, WCHAR* out, int out_cap)
{
    (void) cp;
    size_t n = in_len < 0 ? strlen(in) + 1 : (size_t) in_len;
    int written = 0;
    for (size_t i = 0; i < n;) {
        unsigned char c = (unsigned char) in[i];
        uint32_t cpnt;
        size_t len;
        if (c < 0x80) { cpnt = c; len = 1; }
        else if ((c & 0xE0) == 0xC0) { cpnt = c & 0x1F; len = 2; }
        else if ((c & 0xF0) == 0xE0) { cpnt = c & 0x0F; len = 3; }
        else if ((c & 0xF8) == 0xF0) { cpnt = c & 0x07; len = 4; }
        else {
            if (flags & MB_ERR_INVALID_CHARS) { SetLastError(ERROR_NO_MORE_FILES + 1000); return 0; }
            cpnt = 0xFFFD; len = 1;
        }
        if (i + len > n) {
            if (flags & MB_ERR_INVALID_CHARS) { SetLastError(ERROR_INVALID_DATA); return 0; }
            cpnt = 0xFFFD; len = n - i;
        } else {
            for (size_t k = 1; k < len; ++k) {
                if (((unsigned char) in[i + k] & 0xC0) != 0x80) {
                    if (flags & MB_ERR_INVALID_CHARS) { SetLastError(ERROR_INVALID_DATA); return 0; }
                    cpnt = 0xFFFD; len = k; break;
                }
                cpnt = (cpnt << 6) | ((unsigned char) in[i + k] & 0x3F);
            }
        }
        if (out_cap != 0) {
            if (written >= out_cap) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
            out[written] = (WCHAR) cpnt;
        }
        ++written;
        i += len;
    }
    return written;
}

FMWIN_INLINE int WideCharToMultiByte(UINT cp, DWORD flags, const WCHAR* in, int in_len, char* out, int out_cap,
                                     const char* def, BOOL* used_def)
{
    (void) cp; (void) flags; (void) def;
    if (used_def) *used_def = FALSE;
    size_t n = in_len < 0 ? wcslen(in) + 1 : (size_t) in_len;
    int written = 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t c = (uint32_t) in[i];
        unsigned char tmp[4];
        int len;
        if (c < 0x80) { tmp[0] = (unsigned char) c; len = 1; }
        else if (c < 0x800) { tmp[0] = 0xC0 | (c >> 6); tmp[1] = 0x80 | (c & 0x3F); len = 2; }
        else if (c < 0x10000) { tmp[0] = 0xE0 | (c >> 12); tmp[1] = 0x80 | ((c >> 6) & 0x3F); tmp[2] = 0x80 | (c & 0x3F); len = 3; }
        else { tmp[0] = 0xF0 | (c >> 18); tmp[1] = 0x80 | ((c >> 12) & 0x3F); tmp[2] = 0x80 | ((c >> 6) & 0x3F); tmp[3] = 0x80 | (c & 0x3F); len = 4; }
        if (out_cap != 0) {
            if (written + len > out_cap) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
            memcpy(out + written, tmp, (size_t) len);
        }
        written += len;
    }
    return written;
}

// ---- handles ---------------------------------------------------------------
enum { FMWIN_FILE = 1, FMWIN_EVENT, FMWIN_MUTEX, FMWIN_THREAD, FMWIN_FIND, FMWIN_PROCESS, FMWIN_NULLDEV };

typedef struct fmwin_obj {
    int kind;
    int fd;
    char* path;
    DIR* dir;
    char* pattern;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    bool signaled, manual, owned;
    pthread_t thread;
    bool joined;
    DWORD exit_code;
    pthread_t owner;
    int recursion;
    int refs;
} fmwin_obj;

FMWIN_INLINE fmwin_obj* fmwin_new(int kind)
{
    fmwin_obj* o = (fmwin_obj*) calloc(1, sizeof(*o));
    if (!o) return NULL;
    o->kind = kind;
    o->fd = -1;
    o->refs = 1;
    pthread_mutex_init(&o->lock, NULL);
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    pthread_cond_init(&o->cond, &attr);
    pthread_condattr_destroy(&attr);
    return o;
}

FMWIN_INLINE BOOL CloseHandle(HANDLE h)
{
    if (!h || h == INVALID_HANDLE_VALUE) { SetLastError(6); return FALSE; }
    fmwin_obj* o = (fmwin_obj*) h;
    if (o->kind == FMWIN_FILE && o->fd >= 0) close(o->fd);
    if (o->kind == FMWIN_FIND && o->dir) closedir(o->dir);
    if (o->kind == FMWIN_THREAD && !o->joined) pthread_detach(o->thread);
    if (--o->refs > 0) return TRUE;
    free(o->path);
    free(o->pattern);
    pthread_mutex_destroy(&o->lock);
    pthread_cond_destroy(&o->cond);
    free(o);
    return TRUE;
}

FMWIN_INLINE BOOL DuplicateHandle(HANDLE a, HANDLE src, HANDLE b, HANDLE* dst, DWORD c, BOOL d, DWORD e)
{
    (void) a; (void) b; (void) c; (void) d; (void) e;
    fmwin_obj* o = (fmwin_obj*) src;
    if (o->kind == FMWIN_FILE) {
        fmwin_obj* n = fmwin_new(FMWIN_FILE);
        n->fd = dup(o->fd);
        n->path = o->path ? strdup(o->path) : NULL;
        *dst = n;
    } else {
        ++o->refs;
        *dst = o;
    }
    return TRUE;
}

// ---- paths -----------------------------------------------------------------
// Callers may use '\\' separators; turn them into '/'.
FMWIN_INLINE char* fmwin_path(const char* in)
{
    char* p = strdup(in ? in : "");
    for (char* c = p; *c; ++c) if (*c == '\\') *c = '/';
    return p;
}

FMWIN_INLINE char* fmwin_path_from_wide(const WCHAR* in, int len)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, in, len, NULL, 0, NULL, NULL);
    char* out = (char*) malloc((size_t) n + 1);
    if (!out) return NULL;
    WideCharToMultiByte(CP_UTF8, 0, in, len, out, n, NULL, NULL);
    out[n] = 0;
    for (char* c = out; *c; ++c) if (*c == '\\') *c = '/';
    return out;
}

// ---- files -----------------------------------------------------------------
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define DELETE 0x00010000u
#define FILE_APPEND_DATA 0x4u
#define FILE_READ_ATTRIBUTES 0x80u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_SHARE_DELETE 4
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define TRUNCATE_EXISTING 5
#define FILE_ATTRIBUTE_READONLY 0x1
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_ATTRIBUTE_TEMPORARY 0x100
#define FILE_ATTRIBUTE_REPARSE_POINT 0x400
#define FILE_FLAG_OPEN_REPARSE_POINT 0x00200000
#define FILE_FLAG_BACKUP_SEMANTICS 0x02000000
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000
#define FILE_FLAG_DELETE_ON_CLOSE 0x04000000
#define SECURITY_SQOS_PRESENT 0x00100000
#define SECURITY_ANONYMOUS 0
#define FILE_TYPE_UNKNOWN 0
#define FILE_TYPE_DISK 1
#define FILE_TYPE_CHAR 2
#define FILE_TYPE_PIPE 3
#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define FILE_END 2
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_COPY_ALLOWED 2
#define MOVEFILE_WRITE_THROUGH 8
#define LOCKFILE_EXCLUSIVE_LOCK 2
#define LOCKFILE_FAIL_IMMEDIATELY 1

typedef struct _FILETIME { DWORD dwLowDateTime, dwHighDateTime; } FILETIME;
typedef union _LARGE_INTEGER {
    struct { DWORD LowPart; LONG HighPart; };
    LONGLONG QuadPart;
} LARGE_INTEGER;
typedef struct _SECURITY_ATTRIBUTES { DWORD nLength; void* lpSecurityDescriptor; BOOL bInheritHandle; } SECURITY_ATTRIBUTES;
typedef SECURITY_ATTRIBUTES* LPSECURITY_ATTRIBUTES;
typedef struct _OVERLAPPED {
    ULONG_PTR Internal, InternalHigh;
    union { struct { DWORD Offset, OffsetHigh; }; void* Pointer; };
    HANDLE hEvent;
} OVERLAPPED;
typedef OVERLAPPED* LPOVERLAPPED;

typedef struct _BY_HANDLE_FILE_INFORMATION {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD dwVolumeSerialNumber, nFileSizeHigh, nFileSizeLow, nNumberOfLinks, nFileIndexHigh, nFileIndexLow;
} BY_HANDLE_FILE_INFORMATION;

typedef struct _WIN32_FILE_ATTRIBUTE_DATA {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA;
typedef enum { GetFileExInfoStandard = 0 } GET_FILEEX_INFO_LEVELS;

typedef struct _WIN32_FIND_DATAA {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1;
    char cFileName[MAX_PATH];
    char cAlternateFileName[14];
} WIN32_FIND_DATAA;

FMWIN_INLINE FILETIME fmwin_filetime(const struct timespec* t)
{
    uint64_t v = ((uint64_t) t->tv_sec + 11644473600ull) * 10000000ull + (uint64_t) t->tv_nsec / 100;
    FILETIME f = {(DWORD) v, (DWORD) (v >> 32)};
    return f;
}

FMWIN_INLINE DWORD fmwin_attributes_from_stat(const struct stat* st)
{
    DWORD a = 0;
    if (S_ISLNK(st->st_mode)) a |= FILE_ATTRIBUTE_REPARSE_POINT;
    if (S_ISDIR(st->st_mode)) a |= FILE_ATTRIBUTE_DIRECTORY;
    if (!(st->st_mode & 0222)) a |= FILE_ATTRIBUTE_READONLY;
    return a ? a : FILE_ATTRIBUTE_NORMAL;
}

FMWIN_INLINE HANDLE CreateFileA(const char* name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                DWORD flags, HANDLE tmpl)
{
    (void) share; (void) sa; (void) tmpl;
    int oflag = O_CLOEXEC;
    bool rd = (access & (GENERIC_READ)) != 0, wr = (access & GENERIC_WRITE) != 0;
    bool append_only = !wr && (access & FILE_APPEND_DATA) != 0;
    oflag |= wr || append_only ? (rd ? O_RDWR : O_WRONLY) : O_RDONLY;
    if (append_only) oflag |= O_APPEND;
    if (flags & FILE_FLAG_OPEN_REPARSE_POINT) oflag |= O_NOFOLLOW;
    switch (disp) {
    case CREATE_NEW: oflag |= O_CREAT | O_EXCL; break;
    case CREATE_ALWAYS: oflag |= O_CREAT | O_TRUNC; break;
    case OPEN_ALWAYS: oflag |= O_CREAT; break;
    case TRUNCATE_EXISTING: oflag |= O_TRUNC; break;
    default: break;
    }
    char* p = fmwin_path(name);
    int fd = open(p, oflag, 0644);
    if (fd < 0 && (oflag & O_NOFOLLOW) && (errno == ELOOP)) {
        // A symlink opened without following: open the link itself as a path.
        fd = open(p, O_PATH | O_NOFOLLOW | O_CLOEXEC);
    }
    if (fd < 0) {
        SetLastError(fmwin_error_from_errno(errno));
        free(p);
        return INVALID_HANDLE_VALUE;
    }
    if (disp == OPEN_ALWAYS || disp == CREATE_ALWAYS) SetLastError(ERROR_SUCCESS);
    fmwin_obj* o = fmwin_new(FMWIN_FILE);
    o->fd = fd;
    o->path = p;
    if (flags & FILE_FLAG_DELETE_ON_CLOSE) unlink(p);
    return o;
}

FMWIN_INLINE HANDLE CreateFileW(const WCHAR* name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                DWORD flags, HANDLE tmpl)
{
    char* p = fmwin_path_from_wide(name, -1);
    HANDLE h = CreateFileA(p, access, share, sa, disp, flags, tmpl);
    free(p);
    return h;
}

#ifdef __cplusplus
// std::filesystem::path::c_str() is narrow on POSIX; accept it directly.
FMWIN_INLINE HANDLE CreateFileW(const char* name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                DWORD flags, HANDLE tmpl)
{
    return CreateFileA(name, access, share, sa, disp, flags, tmpl);
}
#endif

FMWIN_INLINE BOOL ReadFile(HANDLE h, void* buf, DWORD n, DWORD* got, LPOVERLAPPED ov)
{
    (void) ov;
    fmwin_obj* o = (fmwin_obj*) h;
    ssize_t r;
    do r = read(o->fd, buf, n); while (r < 0 && errno == EINTR);
    if (r < 0) { SetLastError(fmwin_error_from_errno(errno)); if (got) *got = 0; return FALSE; }
    if (got) *got = (DWORD) r;
    return TRUE;
}

FMWIN_INLINE BOOL WriteFile(HANDLE h, const void* buf, DWORD n, DWORD* put, LPOVERLAPPED ov)
{
    (void) ov;
    fmwin_obj* o = (fmwin_obj*) h;
    DWORD total = 0;
    while (total < n) {
        ssize_t r = write(o->fd, (const char*) buf + total, n - total);
        if (r < 0) {
            if (errno == EINTR) continue;
            SetLastError(fmwin_error_from_errno(errno));
            if (put) *put = total;
            return FALSE;
        }
        total += (DWORD) r;
    }
    if (put) *put = total;
    return TRUE;
}

FMWIN_INLINE BOOL FlushFileBuffers(HANDLE h)
{
    fmwin_obj* o = (fmwin_obj*) h;
    if (fsync(o->fd) != 0 && errno != EINVAL && errno != EROFS) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    return TRUE;
}

FMWIN_INLINE BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER* size)
{
    struct stat st;
    if (fstat(((fmwin_obj*) h)->fd, &st) != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    size->QuadPart = st.st_size;
    return TRUE;
}

FMWIN_INLINE DWORD GetFileType(HANDLE h)
{
    struct stat st;
    if (fstat(((fmwin_obj*) h)->fd, &st) != 0) return FILE_TYPE_UNKNOWN;
    if (S_ISREG(st.st_mode) || S_ISDIR(st.st_mode)) return FILE_TYPE_DISK;
    if (S_ISCHR(st.st_mode)) return FILE_TYPE_CHAR;
    if (S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode)) return FILE_TYPE_PIPE;
    return FILE_TYPE_UNKNOWN;
}

FMWIN_INLINE BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER dist, LARGE_INTEGER* out, DWORD method)
{
    off_t r = lseek(((fmwin_obj*) h)->fd, (off_t) dist.QuadPart,
                    method == FILE_END ? SEEK_END : method == FILE_CURRENT ? SEEK_CUR : SEEK_SET);
    if (r < 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    if (out) out->QuadPart = r;
    return TRUE;
}

#define INVALID_SET_FILE_POINTER ((DWORD) -1)
FMWIN_INLINE DWORD SetFilePointer(HANDLE h, LONG low, LONG* high, DWORD method)
{
    LARGE_INTEGER dist, out;
    dist.QuadPart = high ? (LONGLONG) (((uint64_t) (uint32_t) *high << 32) | (uint32_t) low) : (LONGLONG) low;
    if (!SetFilePointerEx(h, dist, &out, method)) return INVALID_SET_FILE_POINTER;
    if (high) *high = out.HighPart;
    return out.LowPart;
}

FMWIN_INLINE BOOL SetEndOfFile(HANDLE h)
{
    int fd = ((fmwin_obj*) h)->fd;
    off_t at = lseek(fd, 0, SEEK_CUR);
    if (at < 0 || ftruncate(fd, at) != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    return TRUE;
}

FMWIN_INLINE void fmwin_fill_info(const struct stat* st, BY_HANDLE_FILE_INFORMATION* i)
{
    memset(i, 0, sizeof(*i));
    i->dwFileAttributes = fmwin_attributes_from_stat(st);
    i->ftCreationTime = fmwin_filetime(&st->st_ctim);
    i->ftLastAccessTime = fmwin_filetime(&st->st_atim);
    i->ftLastWriteTime = fmwin_filetime(&st->st_mtim);
    i->dwVolumeSerialNumber = (DWORD) st->st_dev;
    i->nFileSizeHigh = (DWORD) ((uint64_t) st->st_size >> 32);
    i->nFileSizeLow = (DWORD) st->st_size;
    i->nNumberOfLinks = (DWORD) st->st_nlink;
    i->nFileIndexHigh = (DWORD) ((uint64_t) st->st_ino >> 32);
    i->nFileIndexLow = (DWORD) st->st_ino;
}

FMWIN_INLINE BOOL GetFileInformationByHandle(HANDLE h, BY_HANDLE_FILE_INFORMATION* info)
{
    struct stat st;
    if (fstat(((fmwin_obj*) h)->fd, &st) != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    fmwin_fill_info(&st, info);
    return TRUE;
}

FMWIN_INLINE DWORD GetFileAttributesA(const char* name)
{
    char* p = fmwin_path(name);
    struct stat st;
    int r = lstat(p, &st);
    free(p);
    if (r != 0) { SetLastError(fmwin_error_from_errno(errno)); return INVALID_FILE_ATTRIBUTES; }
    return fmwin_attributes_from_stat(&st);
}

FMWIN_INLINE DWORD GetFileAttributesW(const WCHAR* name)
{
    char* p = fmwin_path_from_wide(name, -1);
    DWORD r = GetFileAttributesA(p);
    free(p);
    return r;
}

#ifdef __cplusplus
FMWIN_INLINE DWORD GetFileAttributesW(const char* name) { return GetFileAttributesA(name); }
#endif

FMWIN_INLINE BOOL GetFileAttributesExA(const char* name, GET_FILEEX_INFO_LEVELS level, void* out)
{
    (void) level;
    char* p = fmwin_path(name);
    struct stat st;
    int r = lstat(p, &st);
    free(p);
    if (r != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    BY_HANDLE_FILE_INFORMATION i;
    fmwin_fill_info(&st, &i);
    WIN32_FILE_ATTRIBUTE_DATA* d = (WIN32_FILE_ATTRIBUTE_DATA*) out;
    d->dwFileAttributes = i.dwFileAttributes;
    d->ftCreationTime = i.ftCreationTime;
    d->ftLastAccessTime = i.ftLastAccessTime;
    d->ftLastWriteTime = i.ftLastWriteTime;
    d->nFileSizeHigh = i.nFileSizeHigh;
    d->nFileSizeLow = i.nFileSizeLow;
    return TRUE;
}

FMWIN_INLINE BOOL DeleteFileA(const char* name)
{
    char* p = fmwin_path(name);
    int r = unlink(p);
    free(p);
    if (r != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    return TRUE;
}

FMWIN_INLINE BOOL DeleteFileW(const WCHAR* name)
{
    char* p = fmwin_path_from_wide(name, -1);
    BOOL r = DeleteFileA(p);
    free(p);
    return r;
}

FMWIN_INLINE BOOL RemoveDirectoryA(const char* name)
{
    char* p = fmwin_path(name);
    int r = rmdir(p);
    free(p);
    if (r != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    return TRUE;
}

FMWIN_INLINE BOOL RemoveDirectoryW(const WCHAR* name)
{
    char* p = fmwin_path_from_wide(name, -1);
    BOOL r = RemoveDirectoryA(p);
    free(p);
    return r;
}

FMWIN_INLINE BOOL CreateDirectoryA(const char* name, LPSECURITY_ATTRIBUTES sa)
{
    (void) sa;
    char* p = fmwin_path(name);
    int r = mkdir(p, 0755);
    free(p);
    if (r != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    return TRUE;
}

FMWIN_INLINE BOOL CreateDirectoryW(const WCHAR* name, LPSECURITY_ATTRIBUTES sa)
{
    char* p = fmwin_path_from_wide(name, -1);
    BOOL r = CreateDirectoryA(p, sa);
    free(p);
    return r;
}

FMWIN_INLINE BOOL fmwin_move(const char* from, const char* to, DWORD flags)
{
    char* a = fmwin_path(from);
    char* b = fmwin_path(to);
    int r;
    if (flags & MOVEFILE_REPLACE_EXISTING) {
        r = rename(a, b);
    } else {
        // Atomic no-replace rename; unlike link(), it also moves directories.
        r = renameat2(AT_FDCWD, a, AT_FDCWD, b, RENAME_NOREPLACE);
        if (r != 0 && (errno == EINVAL || errno == ENOSYS)) {
            // Filesystem without RENAME_NOREPLACE: a hard link keeps the
            // no-replace guarantee for files.
            r = link(a, b);
            if (r == 0) r = unlink(a);
        }
    }
    int e = errno;
    free(a);
    free(b);
    if (r != 0) { SetLastError(fmwin_error_from_errno(e)); return FALSE; }
    return TRUE;
}
FMWIN_INLINE BOOL MoveFileExA(const char* from, const char* to, DWORD flags) { return fmwin_move(from, to, flags); }
FMWIN_INLINE BOOL MoveFileExW(const WCHAR* from, const WCHAR* to, DWORD flags)
{
    char* a = fmwin_path_from_wide(from, -1);
    char* b = fmwin_path_from_wide(to, -1);
    BOOL r = fmwin_move(a, b, flags);
    free(a);
    free(b);
    return r;
}

FMWIN_INLINE BOOL CopyFileA(const char* from, const char* to, BOOL fail_if_exists)
{
    char* a = fmwin_path(from);
    char* b = fmwin_path(to);
    int in = open(a, O_RDONLY | O_CLOEXEC);
    int out = in < 0 ? -1 : open(b, O_WRONLY | O_CREAT | O_CLOEXEC | (fail_if_exists ? O_EXCL : O_TRUNC), 0644);
    BOOL ok = FALSE;
    if (in >= 0 && out >= 0) {
        char buf[65536];
        ssize_t n;
        ok = TRUE;
        while ((n = read(in, buf, sizeof(buf))) > 0) {
            if (write(out, buf, (size_t) n) != n) { ok = FALSE; break; }
        }
        if (n < 0) ok = FALSE;
    }
    if (!ok) SetLastError(fmwin_error_from_errno(errno));
    if (in >= 0) close(in);
    if (out >= 0) close(out);
    free(a);
    free(b);
    return ok;
}

// FindFirstFile supports "dir/*" and "dir/*.ext" style patterns.
FMWIN_INLINE bool fmwin_glob(const char* pat, const char* s)
{
    if (!*pat) return !*s;
    if (*pat == '*') {
        for (const char* t = s;; ++t) {
            if (fmwin_glob(pat + 1, t)) return true;
            if (!*t) return false;
        }
    }
    if (*pat == '?' ? *s != 0 : (*pat == *s)) return fmwin_glob(pat + 1, s + 1);
    return false;
}

FMWIN_INLINE BOOL FindNextFileA(HANDLE h, WIN32_FIND_DATAA* out)
{
    fmwin_obj* o = (fmwin_obj*) h;
    struct dirent* e;
    while ((e = readdir(o->dir)) != NULL) {
        if (!fmwin_glob(o->pattern, e->d_name)) continue;
        memset(out, 0, sizeof(*out));
        size_t full = strlen(o->path) + strlen(e->d_name) + 2;
        char* p = (char*) malloc(full);
        snprintf(p, full, "%s/%s", o->path, e->d_name);
        struct stat st;
        if (lstat(p, &st) == 0) {
            BY_HANDLE_FILE_INFORMATION i;
            fmwin_fill_info(&st, &i);
            out->dwFileAttributes = i.dwFileAttributes;
            out->ftCreationTime = i.ftCreationTime;
            out->ftLastAccessTime = i.ftLastAccessTime;
            out->ftLastWriteTime = i.ftLastWriteTime;
            out->nFileSizeHigh = i.nFileSizeHigh;
            out->nFileSizeLow = i.nFileSizeLow;
        } else {
            out->dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
        }
        free(p);
        snprintf(out->cFileName, sizeof(out->cFileName), "%s", e->d_name);
        return TRUE;
    }
    SetLastError(ERROR_NO_MORE_FILES);
    return FALSE;
}

FMWIN_INLINE HANDLE FindFirstFileA(const char* pattern, WIN32_FIND_DATAA* out)
{
    char* p = fmwin_path(pattern);
    char* slash = strrchr(p, '/');
    const char* dir = ".";
    const char* base = p;
    if (slash) { *slash = 0; dir = slash == p ? "/" : p; base = slash + 1; }
    DIR* d = opendir(dir);
    if (!d) { SetLastError(fmwin_error_from_errno(errno)); free(p); return INVALID_HANDLE_VALUE; }
    fmwin_obj* o = fmwin_new(FMWIN_FIND);
    o->dir = d;
    o->path = strdup(dir);
    o->pattern = strdup(base);
    free(p);
    if (!FindNextFileA(o, out)) {
        SetLastError(ERROR_FILE_NOT_FOUND);
        CloseHandle(o);
        return INVALID_HANDLE_VALUE;
    }
    return o;
}
FMWIN_INLINE BOOL FindClose(HANDLE h) { return CloseHandle(h); }

FMWIN_INLINE DWORD GetFullPathNameA(const char* name, DWORD cap, char* buf, char** file_part)
{
    char* p = fmwin_path(name);
    char tmp[PATH_MAX * 2];
    if (p[0] == '/') {
        snprintf(tmp, sizeof(tmp), "%s", p);
    } else {
        char cwd[PATH_MAX];
        if (!getcwd(cwd, sizeof(cwd))) cwd[0] = 0;
        snprintf(tmp, sizeof(tmp), "%s/%s", cwd, p);
    }
    free(p);
    // Collapse "." and ".." lexically, matching Windows semantics.
    char* out = (char*) malloc(strlen(tmp) + 2);
    size_t len = 0;
    for (char* tok = tmp; *tok;) {
        while (*tok == '/') ++tok;
        char* end = tok;
        while (*end && *end != '/') ++end;
        size_t n = (size_t) (end - tok);
        if (n == 1 && tok[0] == '.') {}
        else if (n == 2 && tok[0] == '.' && tok[1] == '.') { while (len > 0 && out[len - 1] != '/') --len; if (len > 0) --len; }
        else if (n) { out[len++] = '/'; memcpy(out + len, tok, n); len += n; }
        tok = end;
    }
    if (len == 0) out[len++] = '/';
    out[len] = 0;
    DWORD need = (DWORD) len;
    if (need + 1 > cap) { free(out); return need + 1; }
    memcpy(buf, out, len + 1);
    if (file_part) { char* s = strrchr(buf, '/'); *file_part = s ? s + 1 : buf; }
    free(out);
    return need;
}

FMWIN_INLINE DWORD GetFullPathNameW(const WCHAR* name, DWORD cap, WCHAR* buf, WCHAR** file_part)
{
    char* in = fmwin_path_from_wide(name, -1);
    char out[PATH_MAX * 2];
    DWORD r = GetFullPathNameA(in, sizeof(out), out, NULL);
    free(in);
    if (r == 0 || r >= sizeof(out)) return 0;
    int need = MultiByteToWideChar(CP_UTF8, 0, out, -1, NULL, 0);
    if ((DWORD) need > cap) return (DWORD) need;
    MultiByteToWideChar(CP_UTF8, 0, out, -1, buf, (int) cap);
    if (file_part) { WCHAR* s = wcsrchr(buf, L'/'); *file_part = s ? s + 1 : buf; }
    return (DWORD) need - 1;
}

#define FILE_NAME_NORMALIZED 0
FMWIN_INLINE DWORD GetFinalPathNameByHandleW(HANDLE h, WCHAR* buf, DWORD cap, DWORD flags)
{
    (void) flags;
    char link[64], path[PATH_MAX + 1];
    snprintf(link, sizeof(link), "/proc/self/fd/%d", ((fmwin_obj*) h)->fd);
    ssize_t n = readlink(link, path, PATH_MAX);
    if (n < 0) { SetLastError(fmwin_error_from_errno(errno)); return 0; }
    path[n] = 0;
    int need = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    if ((DWORD) need > cap) return (DWORD) need;
    MultiByteToWideChar(CP_UTF8, 0, path, -1, buf, (int) cap);
    return (DWORD) need - 1;
}

// SetFileInformationByHandle: rename and delete-on-close disposition only.
typedef enum { FileRenameInfo = 3, FileDispositionInfo = 4 } FILE_INFO_BY_HANDLE_CLASS;
typedef struct _FILE_RENAME_INFO {
    BOOL ReplaceIfExists;
    HANDLE RootDirectory;
    DWORD FileNameLength;
    WCHAR FileName[1];
} FILE_RENAME_INFO;
typedef struct _FILE_DISPOSITION_INFO { BOOL DeleteFile; } FILE_DISPOSITION_INFO;

FMWIN_INLINE BOOL SetFileInformationByHandle(HANDLE h, FILE_INFO_BY_HANDLE_CLASS cls, void* info, DWORD size)
{
    (void) size;
    fmwin_obj* o = (fmwin_obj*) h;
    if (cls == FileDispositionInfo) {
        if (((FILE_DISPOSITION_INFO*) info)->DeleteFile && o->path) unlink(o->path);
        return TRUE;
    }
    if (cls == FileRenameInfo) {
        FILE_RENAME_INFO* r = (FILE_RENAME_INFO*) info;
        char* dest = fmwin_path_from_wide(r->FileName, (int) (r->FileNameLength / sizeof(WCHAR)));
        if (!dest) return FALSE;
        BOOL ok = fmwin_move(o->path, dest, r->ReplaceIfExists ? MOVEFILE_REPLACE_EXISTING : 0);
        if (ok) { free(o->path); o->path = dest; } else free(dest);
        return ok;
    }
    SetLastError(ERROR_INVALID_PARAMETER);
    return FALSE;
}

FMWIN_INLINE BOOL LockFileEx(HANDLE h, DWORD flags, DWORD reserved, DWORD lo, DWORD hi, LPOVERLAPPED ov)
{
    (void) reserved; (void) lo; (void) hi; (void) ov;
    int op = (flags & LOCKFILE_EXCLUSIVE_LOCK) ? LOCK_EX : LOCK_SH;
    if (flags & LOCKFILE_FAIL_IMMEDIATELY) op |= LOCK_NB;
    if (flock(((fmwin_obj*) h)->fd, op) != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    return TRUE;
}
FMWIN_INLINE BOOL UnlockFileEx(HANDLE h, DWORD reserved, DWORD lo, DWORD hi, LPOVERLAPPED ov)
{
    (void) reserved; (void) lo; (void) hi; (void) ov;
    return flock(((fmwin_obj*) h)->fd, LOCK_UN) == 0;
}

FMWIN_INLINE DWORD GetEnvironmentVariableA(const char* name, char* buf, DWORD cap)
{
    const char* v = getenv(name);
    if (!v) { SetLastError(203); return 0; }
    size_t n = strlen(v);
    if (n + 1 > cap) return (DWORD) n + 1;
    memcpy(buf, v, n + 1);
    return (DWORD) n;
}
FMWIN_INLINE BOOL SetEnvironmentVariableA(const char* name, const char* value)
{
    int r = value ? setenv(name, value, 1) : unsetenv(name);
    if (r != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    return TRUE;
}
FMWIN_INLINE DWORD GetEnvironmentVariableW(const WCHAR* name, WCHAR* buf, DWORD cap)
{
    char* n = fmwin_path_from_wide(name, -1);
    const char* v = getenv(n);
    free(n);
    if (!v) { SetLastError(203); return 0; }
    int need = MultiByteToWideChar(CP_UTF8, 0, v, -1, NULL, 0);
    if ((DWORD) need > cap) return (DWORD) need;
    MultiByteToWideChar(CP_UTF8, 0, v, -1, buf, (int) cap);
    return (DWORD) need - 1;
}

FMWIN_INLINE DWORD GetTempPathA(DWORD cap, char* buf)
{
    const char* t = getenv("TMPDIR");
    if (!t || !*t) t = "/tmp";
    int n = snprintf(buf, cap, "%s/", t);
    return (DWORD) n;
}

extern char __executable_start;
FMWIN_INLINE DWORD GetModuleFileNameA(HMODULE m, char* buf, DWORD cap)
{
    char tmp[PATH_MAX];
    ssize_t n;
    struct link_map* map = NULL;
    if (m != NULL && m != (HMODULE) &__executable_start &&
        dlinfo(m, RTLD_DI_LINKMAP, &map) == 0 && map && map->l_name && map->l_name[0]) {
        n = (ssize_t) strnlen(map->l_name, sizeof(tmp) - 1);
        memcpy(tmp, map->l_name, (size_t) n);
    } else {
        n = readlink("/proc/self/exe", tmp, sizeof(tmp) - 1);
    }
    if (n < 0) return 0;
    tmp[n] = 0;
    if ((DWORD) n + 1 > cap) { if (cap) { memcpy(buf, tmp, cap - 1); buf[cap - 1] = 0; } SetLastError(ERROR_INSUFFICIENT_BUFFER); return cap; }
    memcpy(buf, tmp, (size_t) n + 1);
    return (DWORD) n;
}
FMWIN_INLINE DWORD GetModuleFileNameW(HMODULE m, WCHAR* buf, DWORD cap)
{
    char tmp[PATH_MAX];
    DWORD n = GetModuleFileNameA(m, tmp, sizeof(tmp));
    if (!n) return 0;
    int need = MultiByteToWideChar(CP_UTF8, 0, tmp, -1, NULL, 0);
    if ((DWORD) need > cap) return cap;
    MultiByteToWideChar(CP_UTF8, 0, tmp, -1, buf, (int) cap);
    return (DWORD) need - 1;
}

// ---- time ------------------------------------------------------------------
typedef struct _SYSTEMTIME { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
FMWIN_INLINE ULONGLONG GetTickCount64(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (ULONGLONG) t.tv_sec * 1000 + (ULONGLONG) t.tv_nsec / 1000000;
}
FMWIN_INLINE DWORD GetTickCount(void) { return (DWORD) GetTickCount64(); }
FMWIN_INLINE BOOL QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 1000000000ll; return TRUE; }
FMWIN_INLINE BOOL QueryPerformanceCounter(LARGE_INTEGER* c)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    c->QuadPart = (LONGLONG) t.tv_sec * 1000000000ll + t.tv_nsec;
    return TRUE;
}
FMWIN_INLINE void GetSystemTime(SYSTEMTIME* s)
{
    time_t now = time(NULL);
    struct tm tmv;
    gmtime_r(&now, &tmv);
    s->wYear = (WORD) (tmv.tm_year + 1900); s->wMonth = (WORD) (tmv.tm_mon + 1); s->wDayOfWeek = (WORD) tmv.tm_wday;
    s->wDay = (WORD) tmv.tm_mday; s->wHour = (WORD) tmv.tm_hour; s->wMinute = (WORD) tmv.tm_min;
    s->wSecond = (WORD) tmv.tm_sec; s->wMilliseconds = 0;
}
FMWIN_INLINE LONG CompareFileTime(const FILETIME* a, const FILETIME* b)
{
    uint64_t x = ((uint64_t) a->dwHighDateTime << 32) | a->dwLowDateTime;
    uint64_t y = ((uint64_t) b->dwHighDateTime << 32) | b->dwLowDateTime;
    return x < y ? -1 : x > y ? 1 : 0;
}
FMWIN_INLINE void Sleep(DWORD ms)
{
    struct timespec t = {(time_t) (ms / 1000), (long) (ms % 1000) * 1000000};
    while (nanosleep(&t, &t) != 0 && errno == EINTR) {}
}
FMWIN_INLINE BOOL SwitchToThread(void) { return sched_yield() == 0; }

// ---- sync ------------------------------------------------------------------
#define WAIT_OBJECT_0 0
#define WAIT_ABANDONED 0x80
#define WAIT_TIMEOUT 0x102
#define WAIT_FAILED 0xffffffffu

typedef DWORD(WINAPI* LPTHREAD_START_ROUTINE)(void*);

FMWIN_INLINE HANDLE CreateEventW(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, const WCHAR* name)
{
    (void) sa; (void) name;
    fmwin_obj* o = fmwin_new(FMWIN_EVENT);
    o->manual = manual != 0;
    o->signaled = initial != 0;
    return o;
}
FMWIN_INLINE HANDLE CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, const char* name)
{
    (void) name;
    return CreateEventW(sa, manual, initial, NULL);
}
FMWIN_INLINE BOOL SetEvent(HANDLE h)
{
    fmwin_obj* o = (fmwin_obj*) h;
    pthread_mutex_lock(&o->lock);
    o->signaled = true;
    pthread_cond_broadcast(&o->cond);
    pthread_mutex_unlock(&o->lock);
    return TRUE;
}
FMWIN_INLINE BOOL ResetEvent(HANDLE h)
{
    fmwin_obj* o = (fmwin_obj*) h;
    pthread_mutex_lock(&o->lock);
    o->signaled = false;
    pthread_mutex_unlock(&o->lock);
    return TRUE;
}
FMWIN_INLINE HANDLE CreateMutexA(LPSECURITY_ATTRIBUTES sa, BOOL initial, const char* name)
{
    (void) sa; (void) name;
    fmwin_obj* o = fmwin_new(FMWIN_MUTEX);
    if (initial) { o->owned = true; o->owner = pthread_self(); o->recursion = 1; }
    return o;
}
FMWIN_INLINE BOOL ReleaseMutex(HANDLE h)
{
    fmwin_obj* o = (fmwin_obj*) h;
    pthread_mutex_lock(&o->lock);
    BOOL ok = o->owned && pthread_equal(o->owner, pthread_self());
    if (ok && --o->recursion == 0) { o->owned = false; pthread_cond_broadcast(&o->cond); }
    pthread_mutex_unlock(&o->lock);
    return ok;
}

// Try to acquire (called with o->lock held). Returns true if the wait is satisfied.
FMWIN_INLINE bool fmwin_try_acquire(fmwin_obj* o)
{
    switch (o->kind) {
    case FMWIN_EVENT:
        if (!o->signaled) return false;
        if (!o->manual) o->signaled = false;
        return true;
    case FMWIN_MUTEX:
        if (o->owned && !pthread_equal(o->owner, pthread_self())) return false;
        o->owned = true; o->owner = pthread_self(); ++o->recursion;
        return true;
    case FMWIN_THREAD:
    case FMWIN_PROCESS:
        return o->signaled;
    default:
        return true;
    }
}

FMWIN_INLINE DWORD WaitForMultipleObjects(DWORD count, const HANDLE* handles, BOOL wait_all, DWORD ms)
{
    // Polling implementation: objects are few and waits are coarse.
    uint64_t deadline = ms == INFINITE ? UINT64_MAX : GetTickCount64() + ms;
    for (;;) {
        if (wait_all) {
            // Acquire each in order; acquisition of auto-reset events is not atomic,
            // which is acceptable for the single-consumer use in this codebase.
            bool all = true;
            for (DWORD i = 0; i < count; ++i) {
                fmwin_obj* o = (fmwin_obj*) handles[i];
                pthread_mutex_lock(&o->lock);
                bool ready = (o->kind == FMWIN_EVENT) ? o->signaled : fmwin_try_acquire(o);
                pthread_mutex_unlock(&o->lock);
                if (!ready) { all = false; break; }
            }
            if (all) {
                for (DWORD i = 0; i < count; ++i) {
                    fmwin_obj* o = (fmwin_obj*) handles[i];
                    pthread_mutex_lock(&o->lock);
                    if (o->kind == FMWIN_EVENT && !o->manual) o->signaled = false;
                    pthread_mutex_unlock(&o->lock);
                }
                return WAIT_OBJECT_0;
            }
        } else {
            for (DWORD i = 0; i < count; ++i) {
                fmwin_obj* o = (fmwin_obj*) handles[i];
                pthread_mutex_lock(&o->lock);
                bool ready = fmwin_try_acquire(o);
                pthread_mutex_unlock(&o->lock);
                if (ready) return WAIT_OBJECT_0 + i;
            }
        }
        if (GetTickCount64() >= deadline) return WAIT_TIMEOUT;
        struct timespec t = {0, 500000};
        nanosleep(&t, NULL);
    }
}

FMWIN_INLINE DWORD WaitForSingleObject(HANDLE h, DWORD ms)
{
    fmwin_obj* o = (fmwin_obj*) h;
    if (!o || h == INVALID_HANDLE_VALUE) return WAIT_FAILED;
    struct timespec until;
    clock_gettime(CLOCK_MONOTONIC, &until);
    if (ms != INFINITE) {
        until.tv_sec += ms / 1000;
        until.tv_nsec += (long) (ms % 1000) * 1000000;
        if (until.tv_nsec >= 1000000000) { until.tv_sec++; until.tv_nsec -= 1000000000; }
    }
    pthread_mutex_lock(&o->lock);
    DWORD result;
    for (;;) {
        if (fmwin_try_acquire(o)) { result = WAIT_OBJECT_0; break; }
        if (ms == INFINITE) {
            pthread_cond_wait(&o->cond, &o->lock);
        } else if (pthread_cond_timedwait(&o->cond, &o->lock, &until) != 0) {
            result = fmwin_try_acquire(o) ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
            break;
        }
    }
    pthread_mutex_unlock(&o->lock);
    return result;
}

typedef struct { LPTHREAD_START_ROUTINE fn; void* arg; fmwin_obj* obj; } fmwin_thread_start;
FMWIN_INLINE void* fmwin_thread_main(void* p)
{
    fmwin_thread_start s = *(fmwin_thread_start*) p;
    free(p);
    DWORD code = s.fn(s.arg);
    pthread_mutex_lock(&s.obj->lock);
    s.obj->exit_code = code;
    s.obj->signaled = true;
    pthread_cond_broadcast(&s.obj->cond);
    pthread_mutex_unlock(&s.obj->lock);
    return NULL;
}
FMWIN_INLINE HANDLE CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, void* arg,
                                 DWORD flags, DWORD* id)
{
    (void) sa; (void) stack; (void) flags;
    fmwin_obj* o = fmwin_new(FMWIN_THREAD);
    o->refs = 2;  // one for the caller's handle, one for the running thread
    fmwin_thread_start* s = (fmwin_thread_start*) malloc(sizeof(*s));
    s->fn = fn; s->arg = arg; s->obj = o;
    if (pthread_create(&o->thread, NULL, fmwin_thread_main, s) != 0) {
        free(s);
        o->refs = 1;
        CloseHandle(o);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    if (id) *id = (DWORD) (uintptr_t) o->thread;
    return o;
}
FMWIN_INLINE DWORD GetCurrentThreadId(void) { return (DWORD) (uintptr_t) pthread_self(); }
FMWIN_INLINE DWORD GetCurrentProcessId(void) { return (DWORD) getpid(); }
FMWIN_INLINE HANDLE GetCurrentProcess(void) { return (HANDLE) (intptr_t) -1; }

typedef struct _SRWLOCK { pthread_rwlock_t* lock; } SRWLOCK, *PSRWLOCK;
#define SRWLOCK_INIT {NULL}
FMWIN_INLINE pthread_rwlock_t* fmwin_srw(SRWLOCK* l)
{
    static pthread_mutex_t init = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&init);
    if (!l->lock) {
        l->lock = (pthread_rwlock_t*) malloc(sizeof(pthread_rwlock_t));
        pthread_rwlock_init(l->lock, NULL);
    }
    pthread_mutex_unlock(&init);
    return l->lock;
}
FMWIN_INLINE void InitializeSRWLock(SRWLOCK* l) { l->lock = NULL; }
FMWIN_INLINE void AcquireSRWLockExclusive(SRWLOCK* l) { pthread_rwlock_wrlock(fmwin_srw(l)); }
FMWIN_INLINE void ReleaseSRWLockExclusive(SRWLOCK* l) { pthread_rwlock_unlock(l->lock); }
FMWIN_INLINE void AcquireSRWLockShared(SRWLOCK* l) { pthread_rwlock_rdlock(fmwin_srw(l)); }
FMWIN_INLINE void ReleaseSRWLockShared(SRWLOCK* l) { pthread_rwlock_unlock(l->lock); }

FMWIN_INLINE LONG InterlockedIncrement(volatile LONG* v) { return __atomic_add_fetch(v, 1, __ATOMIC_SEQ_CST); }
FMWIN_INLINE LONG InterlockedDecrement(volatile LONG* v) { return __atomic_sub_fetch(v, 1, __ATOMIC_SEQ_CST); }

// ---- memory ----------------------------------------------------------------
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_DECOMMIT 0x4000
#define MEM_RELEASE 0x8000
#define PAGE_NOACCESS 0x01
#define PAGE_READONLY 0x02
#define PAGE_READWRITE 0x04
typedef struct _SYSTEM_INFO {
    DWORD dwOemId, dwPageSize;
    void *lpMinimumApplicationAddress, *lpMaximumApplicationAddress;
    DWORD_PTR dwActiveProcessorMask;
    DWORD dwNumberOfProcessors, dwProcessorType, dwAllocationGranularity;
    WORD wProcessorLevel, wProcessorRevision;
} SYSTEM_INFO;
FMWIN_INLINE void GetSystemInfo(SYSTEM_INFO* si)
{
    memset(si, 0, sizeof(*si));
    si->dwPageSize = (DWORD) sysconf(_SC_PAGESIZE);
    si->dwAllocationGranularity = si->dwPageSize;
    si->dwNumberOfProcessors = (DWORD) sysconf(_SC_NPROCESSORS_ONLN);
}
FMWIN_INLINE int fmwin_prot(DWORD p) { return p == PAGE_NOACCESS ? PROT_NONE : p == PAGE_READONLY ? PROT_READ : PROT_READ | PROT_WRITE; }
// Allocations made with a NULL address carry a one-page header recording the size so
// that VirtualFree(p, 0, MEM_RELEASE) can unmap them. The returned pointer is page aligned.
FMWIN_INLINE void* VirtualAlloc(void* addr, SIZE_T size, DWORD type, DWORD protect)
{
    if (addr) {
        if (mprotect(addr, size, fmwin_prot(protect)) != 0) { SetLastError(fmwin_error_from_errno(errno)); return NULL; }
        return addr;
    }
    size_t page = (size_t) sysconf(_SC_PAGESIZE);
    size_t total = ((size + page - 1) & ~(page - 1)) + page;
    char* base = (char*) mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED) { SetLastError(fmwin_error_from_errno(errno)); return NULL; }
    *(size_t*) base = total;
    mprotect(base, page, PROT_READ);
    if (protect != PAGE_READWRITE) mprotect(base + page, total - page, fmwin_prot(protect));
    (void) type;
    return base + page;
}
FMWIN_INLINE BOOL VirtualFree(void* addr, SIZE_T size, DWORD type)
{
    size_t page = (size_t) sysconf(_SC_PAGESIZE);
    if (type & MEM_RELEASE) {
        char* base = (char*) addr - page;
        return munmap(base, *(size_t*) base) == 0;
    }
    if (type & MEM_DECOMMIT) return madvise(addr, size, MADV_DONTNEED) == 0;
    return FALSE;
}
FMWIN_INLINE BOOL VirtualProtect(void* addr, SIZE_T size, DWORD protect, DWORD* old)
{
    if (old) *old = PAGE_READWRITE;
    if (mprotect(addr, size, fmwin_prot(protect)) != 0) { SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    return TRUE;
}

// ---- dynamic libraries -----------------------------------------------------
#define LOAD_LIBRARY_SEARCH_DEFAULT_DIRS 0x1000
#define LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR 0x100
// Only the executable itself is a module: its load address lets crash reports
// and traces print image offsets, as on Windows.
// The executable's handle is its load address, so crash reports and traces can
// print image offsets as on Windows. Other modules are dlopen handles, opened
// RTLD_LOCAL because every fighter module exports the same entry point names.
#define GET_MODULE_HANDLE_EX_FLAG_PIN 0x1
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 0x2
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 0x4
FMWIN_INLINE HMODULE GetModuleHandleA(const char* n)
{
    if (!n) return (HMODULE) &__executable_start;
    void* h = dlopen(n, RTLD_NOW | RTLD_LOCAL | RTLD_NOLOAD);
    if (h) dlclose(h); // GetModuleHandle does not take a reference
    else SetLastError(ERROR_MOD_NOT_FOUND);
    return (HMODULE) h;
}
FMWIN_INLINE HMODULE GetModuleHandleW(const WCHAR* n)
{
    if (!n) return (HMODULE) &__executable_start;
    char tmp[PATH_MAX];
    if (!WideCharToMultiByte(CP_UTF8, 0, n, -1, tmp, sizeof(tmp), NULL, NULL)) return NULL;
    return GetModuleHandleA(tmp);
}
FMWIN_INLINE BOOL GetModuleHandleExA(DWORD flags, const char* n, HMODULE* out)
{
    if (!out) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    *out = NULL;
    const char* file = n;
    Dl_info info;
    if (flags & GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS) {
        if (!dladdr((const void*) n, &info) || !info.dli_fname) { SetLastError(ERROR_MOD_NOT_FOUND); return FALSE; }
        if (info.dli_fbase == (void*) &__executable_start) { *out = (HMODULE) &__executable_start; return TRUE; }
        file = info.dli_fname;
    }
    if (!file) { *out = (HMODULE) &__executable_start; return TRUE; }
    void* h = dlopen(file, RTLD_NOW | RTLD_LOCAL | RTLD_NOLOAD |
                           ((flags & GET_MODULE_HANDLE_EX_FLAG_PIN) ? RTLD_NODELETE : 0));
    if (!h) { SetLastError(ERROR_MOD_NOT_FOUND); return FALSE; }
    if (flags & GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT) dlclose(h);
    *out = (HMODULE) h;
    return TRUE;
}
FMWIN_INLINE HMODULE LoadLibraryExA(const char* n, HANDLE f, DWORD fl)
{
    (void) f; (void) fl;
    if (!n || !*n) { SetLastError(ERROR_INVALID_PARAMETER); return NULL; }
    void* h = dlopen(n, RTLD_NOW | RTLD_LOCAL);
    if (!h) SetLastError(ERROR_MOD_NOT_FOUND);
    return (HMODULE) h;
}
FMWIN_INLINE HMODULE LoadLibraryA(const char* n) { return LoadLibraryExA(n, NULL, 0); }
FMWIN_INLINE HMODULE LoadLibraryExW(const WCHAR* n, HANDLE f, DWORD fl)
{
    char tmp[PATH_MAX];
    if (!n || !WideCharToMultiByte(CP_UTF8, 0, n, -1, tmp, sizeof(tmp), NULL, NULL)) { SetLastError(ERROR_INVALID_PARAMETER); return NULL; }
    return LoadLibraryExA(tmp, f, fl);
}
FMWIN_INLINE HMODULE LoadLibraryW(const WCHAR* n) { return LoadLibraryExW(n, NULL, 0); }
FMWIN_INLINE FARPROC GetProcAddress(HMODULE m, const char* n)
{
    void* h = (!m || m == (HMODULE) &__executable_start) ? RTLD_DEFAULT : (void*) m;
    void* p = n ? dlsym(h, n) : NULL;
    if (!p) SetLastError(ERROR_PROC_NOT_FOUND);
    return (FARPROC) p;
}
FMWIN_INLINE BOOL FreeLibrary(HMODULE m)
{
    if (!m || m == (HMODULE) &__executable_start) return TRUE;
    return dlclose(m) == 0;
}
FMWIN_INLINE HWND GetActiveWindow(void) { return NULL; }

FMWIN_INLINE HANDLE LocalFree(HANDLE p) { free(p); return NULL; }

#ifdef __cplusplus
}
#endif

// --- misc process/system helpers ---
#define SPI_GETCLIENTAREAANIMATION 0x1042
FMWIN_INLINE BOOL SystemParametersInfoW(UINT action, UINT p1, void* p2, UINT flags)
{
    (void) p1; (void) flags;
    if (action == SPI_GETCLIENTAREAANIMATION && p2) *(BOOL*) p2 = TRUE;
    return TRUE;
}
FMWIN_INLINE BOOL GetProcessTimes(HANDLE h, FILETIME* created, FILETIME* exited, FILETIME* kernel, FILETIME* user)
{
    (void) h;
    struct timespec t;
    memset(created, 0, sizeof(*created)); memset(exited, 0, sizeof(*exited));
    memset(kernel, 0, sizeof(*kernel)); memset(user, 0, sizeof(*user));
    // Approximate the process start with "now - uptime of this process".
    clock_gettime(CLOCK_REALTIME, &t);
    struct timespec cpu;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu);
    *created = fmwin_filetime(&t);
    return TRUE;
}
FMWIN_INLINE BOOL K32EnumProcessModules(HANDLE h, HMODULE* mods, DWORD cb, DWORD* needed)
{
    (void) h;
    if (needed) *needed = 0;
    (void) mods; (void) cb;
    return TRUE;
}
FMWIN_INLINE UINT GetTempFileNameA(const char* dir, const char* prefix, UINT unique, char* out)
{
    (void) unique;
    char* d = fmwin_path(dir);
    snprintf(out, MAX_PATH, "%s/%.3sXXXXXX", d, prefix);
    free(d);
    int fd = mkstemp(out);
    if (fd < 0) { SetLastError(fmwin_error_from_errno(errno)); return 0; }
    close(fd);
    return 1;
}
FMWIN_INLINE DWORD GetTempPathW(DWORD cap, WCHAR* buf)
{
    char tmp[PATH_MAX];
    DWORD n = GetTempPathA(sizeof(tmp), tmp);
    if (!n || n >= sizeof(tmp)) return 0;
    int need = MultiByteToWideChar(CP_UTF8, 0, tmp, -1, NULL, 0);
    if ((DWORD) need > cap) return (DWORD) need;
    MultiByteToWideChar(CP_UTF8, 0, tmp, -1, buf, (int) cap);
    return (DWORD) need - 1;
}
FMWIN_INLINE UINT GetTempFileNameW(const WCHAR* dir, const WCHAR* prefix, UINT unique, WCHAR* out)
{
    char d[PATH_MAX], p[16], o[PATH_MAX];
    if (!WideCharToMultiByte(CP_UTF8, 0, dir, -1, d, sizeof(d), NULL, NULL) ||
        !WideCharToMultiByte(CP_UTF8, 0, prefix, -1, p, sizeof(p), NULL, NULL)) { SetLastError(ERROR_INVALID_PARAMETER); return 0; }
    UINT r = GetTempFileNameA(d, p, unique, o);
    if (r && !MultiByteToWideChar(CP_UTF8, 0, o, -1, out, MAX_PATH)) return 0;
    return r;
}
FMWIN_INLINE USHORT CaptureStackBackTrace(DWORD skip, DWORD count, void** frames, DWORD* hash)
{
    void* captured[128];
    int total = backtrace(captured, (int) (sizeof(captured) / sizeof(captured[0])));
    // backtrace includes this function's own frame; Windows' skip does not.
    DWORD first = skip + 1, n = 0;
    for (DWORD i = first; i < (DWORD) total && n < count; ++i) frames[n++] = captured[i];
    if (hash) *hash = 0;
    return (USHORT) n;
}
FMWIN_INLINE void GetCurrentThreadStackLimits(ULONG_PTR* low, ULONG_PTR* high)
{
    pthread_attr_t a;
    void* addr = NULL; size_t size = 0;
    *low = *high = 0;
    if (pthread_getattr_np(pthread_self(), &a) == 0) {
        pthread_attr_getstack(&a, &addr, &size);
        pthread_attr_destroy(&a);
        *low = (ULONG_PTR) addr; *high = (ULONG_PTR) addr + size;
    }
}

// --- vectored exception handling (access violations only, via SIGSEGV/SIGBUS) ---
#define EXCEPTION_ACCESS_VIOLATION 0xC0000005u
#define EXCEPTION_CONTINUE_EXECUTION (-1)
#define EXCEPTION_CONTINUE_SEARCH 0
#define EXCEPTION_EXECUTE_HANDLER 1
typedef struct _EXCEPTION_RECORD {
    DWORD ExceptionCode;
    DWORD ExceptionFlags;
    struct _EXCEPTION_RECORD* ExceptionRecord;
    void* ExceptionAddress;
    DWORD NumberParameters;
    ULONG_PTR ExceptionInformation[15];
} EXCEPTION_RECORD;
typedef struct _EXCEPTION_POINTERS { EXCEPTION_RECORD* ExceptionRecord; void* ContextRecord; } EXCEPTION_POINTERS;
typedef LONG (*PVECTORED_EXCEPTION_HANDLER)(EXCEPTION_POINTERS*);
// Defined once in fmwin_compat.c so every translation unit shares the handler.
#ifdef __cplusplus
extern "C" {
#endif
extern PVECTORED_EXCEPTION_HANDLER fmwin_veh;
extern struct sigaction fmwin_old_segv, fmwin_old_bus;
void fmwin_segv(int sig, siginfo_t* info, void* uc);
#ifdef __cplusplus
}
#endif
FMWIN_INLINE void* AddVectoredExceptionHandler(ULONG first, PVECTORED_EXCEPTION_HANDLER h)
{
    (void) first;
    fmwin_veh = h;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = fmwin_segv;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &fmwin_old_segv);
    sigaction(SIGBUS, &sa, &fmwin_old_bus);
    return (void*) h;
}
FMWIN_INLINE ULONG RemoveVectoredExceptionHandler(void* h)
{
    (void) h;
    sigaction(SIGSEGV, &fmwin_old_segv, NULL);
    sigaction(SIGBUS, &fmwin_old_bus, NULL);
    fmwin_veh = NULL;
    return 1;
}

// --- process creation (fork/exec) ---
#include <sys/wait.h>
#include <unistd.h>
#define STARTF_USESTDHANDLES 0x100
#define CREATE_NO_WINDOW 0x08000000
#define CREATE_SUSPENDED 0x00000004
#define STILL_ACTIVE 259
#define EXTENDED_STARTUPINFO_PRESENT 0x00080000
#define PROC_THREAD_ATTRIBUTE_HANDLE_LIST 0x00020002
typedef void* LPPROC_THREAD_ATTRIBUTE_LIST;
typedef struct _STARTUPINFOA {
    DWORD cb; char* lpReserved; char* lpDesktop; char* lpTitle;
    DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
    WORD wShowWindow, cbReserved2; BYTE* lpReserved2;
    HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOA;
typedef struct _STARTUPINFOEXA { STARTUPINFOA StartupInfo; LPPROC_THREAD_ATTRIBUTE_LIST lpAttributeList; } STARTUPINFOEXA;
typedef struct _PROCESS_INFORMATION { HANDLE hProcess; HANDLE hThread; DWORD dwProcessId; DWORD dwThreadId; } PROCESS_INFORMATION;
FMWIN_INLINE BOOL InitializeProcThreadAttributeList(LPPROC_THREAD_ATTRIBUTE_LIST l, DWORD n, DWORD f, SIZE_T* size)
{
    (void) l; (void) n; (void) f;
    if (size && !*size) { *size = 16; SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    return TRUE;
}
FMWIN_INLINE BOOL UpdateProcThreadAttribute(LPPROC_THREAD_ATTRIBUTE_LIST l, DWORD f, DWORD_PTR a, void* v, SIZE_T cb, void* o, SIZE_T* r)
{ (void) l; (void) f; (void) a; (void) v; (void) cb; (void) o; (void) r; return TRUE; }
FMWIN_INLINE void DeleteProcThreadAttributeList(LPPROC_THREAD_ATTRIBUTE_LIST l) { (void) l; }
typedef struct { fmwin_obj* obj; pid_t pid; } fmwin_proc_wait;
FMWIN_INLINE void* fmwin_proc_waiter(void* p)
{
    fmwin_proc_wait w = *(fmwin_proc_wait*) p;
    free(p);
    int st = 0;
    while (waitpid(w.pid, &st, 0) < 0 && errno == EINTR) {}
    pthread_mutex_lock(&w.obj->lock);
    w.obj->exit_code = WIFEXITED(st) ? (DWORD) WEXITSTATUS(st) : 1;
    w.obj->signaled = true;
    pthread_cond_broadcast(&w.obj->cond);
    pthread_mutex_unlock(&w.obj->lock);
    CloseHandle(w.obj);  // drop the waiter's reference
    return NULL;
}
FMWIN_INLINE BOOL CreateProcessA(const char* app, char* cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL inherit,
                                 DWORD flags, void* env, const char* dir, STARTUPINFOA* si, PROCESS_INFORMATION* pi)
{
    (void) pa; (void) ta; (void) env;
    char* argv[64]; int argc = 0;
    char* copy = strdup(cmd ? cmd : app);
    for (char* c = copy; *c && argc < 63;) {
        while (*c == ' ') ++c;
        if (!*c) break;
        if (*c == '"') { argv[argc++] = ++c; while (*c && *c != '"') ++c; }
        else { argv[argc++] = c; while (*c && *c != ' ') ++c; }
        if (*c) *c++ = 0;
    }
    argv[argc] = NULL;
    int fds[3] = {-1, -1, -1};
    if (inherit && si && (si->dwFlags & STARTF_USESTDHANDLES)) {
        HANDLE hs[3] = {si->hStdInput, si->hStdOutput, si->hStdError};
        for (int i = 0; i < 3; ++i) if (hs[i] && hs[i] != INVALID_HANDLE_VALUE) fds[i] = ((fmwin_obj*) hs[i])->fd;
    }
    // A suspended child waits on a pipe before exec; ResumeThread releases it.
    int gate[2] = {-1, -1};
    if ((flags & CREATE_SUSPENDED) && pipe(gate) != 0) { free(copy); SetLastError(fmwin_error_from_errno(errno)); return FALSE; }
    pid_t pid = fork();
    if (pid < 0) {
        if (gate[0] >= 0) { close(gate[0]); close(gate[1]); }
        free(copy); SetLastError(fmwin_error_from_errno(errno)); return FALSE;
    }
    if (pid == 0) {
        if (gate[0] >= 0) {
            close(gate[1]);
            char go;
            while (read(gate[0], &go, 1) < 0 && errno == EINTR) {}
            close(gate[0]);
        }
        for (int i = 0; i < 3; ++i) if (fds[i] >= 0) dup2(fds[i], i);
        if (dir && chdir(dir) != 0) _exit(126);
        execv(app ? app : argv[0], argv);
        _exit(127);
    }
    free(copy);
    fmwin_obj* o = fmwin_new(FMWIN_PROCESS);
    o->fd = (int) pid;
    o->refs = 2;
    fmwin_proc_wait* w = (fmwin_proc_wait*) malloc(sizeof(*w));
    w->obj = o; w->pid = pid;
    pthread_t t;
    pthread_create(&t, NULL, fmwin_proc_waiter, w);
    pthread_detach(t);
    pi->hProcess = o;
    pi->hThread = fmwin_new(FMWIN_EVENT);
    if (gate[0] >= 0) {
        close(gate[0]);
        ((fmwin_obj*) pi->hThread)->fd = gate[1];
    }
    pi->dwProcessId = (DWORD) pid;
    pi->dwThreadId = 0;
    return TRUE;
}
// Only the primary thread of a CREATE_SUSPENDED process can be resumed.
FMWIN_INLINE DWORD ResumeThread(HANDLE h)
{
    fmwin_obj* o = (fmwin_obj*) h;
    if (!o || o->kind != FMWIN_EVENT || o->fd < 0) return 0;
    char go = 1;
    while (write(o->fd, &go, 1) < 0 && errno == EINTR) {}
    close(o->fd);
    o->fd = -1;
    return 1;
}
FMWIN_INLINE BOOL TerminateProcess(HANDLE h, UINT code) { (void) code; return kill((pid_t) ((fmwin_obj*) h)->fd, SIGKILL) == 0; }
FMWIN_INLINE BOOL GetExitCodeProcess(HANDLE h, DWORD* code)
{
    fmwin_obj* o = (fmwin_obj*) h;
    pthread_mutex_lock(&o->lock);
    *code = o->signaled ? o->exit_code : 259;
    pthread_mutex_unlock(&o->lock);
    return TRUE;
}

#ifndef _countof
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
#endif

#endif
