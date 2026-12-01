// Out-of-line parts of the Win32 compat layer, linked into every native
// executable on non-Windows builds (see CMakeLists.txt).
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

__thread DWORD fmwin_last_error;

// Native code builds paths with '\' separators. The Win32 file functions in
// windows.h convert them; executables link with --wrap=fopen so that direct
// fopen/std::fopen calls get the same conversion.
FILE* __real_fopen(const char* path, const char* mode);

FILE* __wrap_fopen(const char* path, const char* mode)
{
    if (path == NULL || strchr(path, '\\') == NULL) {
        return __real_fopen(path, mode);
    }
    char converted[4096];
    size_t length = strlen(path);
    if (length >= sizeof(converted)) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    for (size_t i = 0; i <= length; ++i) {
        converted[i] = path[i] == '\\' ? '/' : path[i];
    }
    return __real_fopen(converted, mode);
}

// Vectored exception handling: one process-wide handler, as on Windows.
PVECTORED_EXCEPTION_HANDLER fmwin_veh;
struct sigaction fmwin_old_segv, fmwin_old_bus;

void fmwin_segv(int sig, siginfo_t* info, void* uc)
{
    EXCEPTION_RECORD rec;
    memset(&rec, 0, sizeof(rec));
    rec.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    rec.ExceptionAddress = info->si_addr;
    rec.NumberParameters = 2;
    rec.ExceptionInformation[0] = 1;
#if defined(__x86_64__)
    rec.ExceptionInformation[0] = (((ucontext_t*) uc)->uc_mcontext.gregs[REG_ERR] & 2) ? 1 : 0;
#endif
    rec.ExceptionInformation[1] = (ULONG_PTR) info->si_addr;
    EXCEPTION_POINTERS ep = { &rec, uc };
    if (fmwin_veh && fmwin_veh(&ep) == EXCEPTION_CONTINUE_EXECUTION) return;
    struct sigaction* old = sig == SIGSEGV ? &fmwin_old_segv : &fmwin_old_bus;
    sigaction(sig, old, NULL);  // re-fault under the previous disposition
}
