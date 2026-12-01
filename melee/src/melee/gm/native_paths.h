#ifndef MELEE_GM_NATIVE_PATHS_H
#define MELEE_GM_NATIVE_PATHS_H

// Native code builds paths with Windows separators. On Linux the Win32 compat
// layer converts them at the file API boundary, but paths the system hands back
// (executable location, full paths) use '/', so searches must accept both.

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
// Include after the file's own <windows.h> so its configuration applies.
#include <windows.h>
/// Environment variable holding the per-user data root (tests redirect it).
#define NATIVE_DATA_ROOT_ENV "LOCALAPPDATA"
#define NATIVE_EXE_SUFFIX ".exe"
#else
#define NATIVE_DATA_ROOT_ENV "XDG_DATA_HOME"
#define NATIVE_EXE_SUFFIX ""
#endif

/// Writes the per-user Freak Melee folder: %LOCALAPPDATA%\Freak Melee on
/// Windows, $XDG_DATA_HOME/Freak Melee (default ~/.local/share/Freak Melee)
/// elsewhere. Does not create it.
static inline bool nativePaths_DataRoot(char* path, size_t capacity)
{
    if (path == NULL || capacity == 0) {
        return false;
    }
    int written;
#ifdef _WIN32
    char app_data[MAX_PATH];
    DWORD length = GetEnvironmentVariableA(NATIVE_DATA_ROOT_ENV, app_data,
                                           sizeof(app_data));
    if (length == 0 || length >= sizeof(app_data)) {
        return false;
    }
    written = snprintf(path, capacity, "%s\\Freak Melee", app_data);
#else
    // The XDG spec says to ignore a relative XDG_DATA_HOME.
    const char* data = getenv(NATIVE_DATA_ROOT_ENV);
    const char* home = getenv("HOME");
    if (data != NULL && data[0] == '/') {
        written = snprintf(path, capacity, "%s/Freak Melee", data);
    } else if (home != NULL && home[0] == '/') {
        written = snprintf(path, capacity, "%s/.local/share/Freak Melee", home);
    } else {
        return false;
    }
#endif
    return written > 0 && (size_t) written < capacity;
}

static inline bool nativePaths_IsSeparator(char c)
{
    return c == '\\' || c == '/';
}

/// The last '\\' or '/' in path, or NULL.
static inline char* nativePaths_LastSeparator(char* path)
{
    char* last = NULL;
    for (char* at = path; *at != '\0'; ++at) {
        if (nativePaths_IsSeparator(*at)) {
            last = at;
        }
    }
    return last;
}

/// Rewrites path in place for APIs outside the compat layer (SDL, std::):
/// '\\' becomes '/' off Windows. No-op on Windows.
static inline char* nativePaths_ToNative(char* path)
{
#ifndef _WIN32
    for (char* at = path; *at != '\0'; ++at) {
        if (*at == '\\') {
            *at = '/';
        }
    }
#endif
    return path;
}

#endif
