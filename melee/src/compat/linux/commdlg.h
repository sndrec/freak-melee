// Common file dialogs, implemented by shelling out to zenity or kdialog when present.
#ifndef FREAK_MELEE_LINUX_COMMDLG_H
#define FREAK_MELEE_LINUX_COMMDLG_H
#include <windows.h>

#define OFN_OVERWRITEPROMPT 0x2
#define OFN_NOCHANGEDIR 0x8
#define OFN_PATHMUSTEXIST 0x800
#define OFN_FILEMUSTEXIST 0x1000
#define OFN_EXPLORER 0x80000

typedef struct tagOFNA {
    DWORD lStructSize;
    HWND hwndOwner;
    HINSTANCE hInstance;
    const char* lpstrFilter;
    char* lpstrCustomFilter;
    DWORD nMaxCustFilter, nFilterIndex;
    char* lpstrFile;
    DWORD nMaxFile;
    char* lpstrFileTitle;
    DWORD nMaxFileTitle;
    const char* lpstrInitialDir;
    const char* lpstrTitle;
    DWORD Flags;
    WORD nFileOffset, nFileExtension;
    const char* lpstrDefExt;
} OPENFILENAMEA;
typedef struct tagOFNW {
    DWORD lStructSize;
    HWND hwndOwner;
    HINSTANCE hInstance;
    const WCHAR* lpstrFilter;
    WCHAR* lpstrCustomFilter;
    DWORD nMaxCustFilter, nFilterIndex;
    WCHAR* lpstrFile;
    DWORD nMaxFile;
    WCHAR* lpstrFileTitle;
    DWORD nMaxFileTitle;
    const WCHAR* lpstrInitialDir;
    const WCHAR* lpstrTitle;
    DWORD Flags;
    WORD nFileOffset, nFileExtension;
    const WCHAR* lpstrDefExt;
} OPENFILENAMEW;

static inline DWORD CommDlgExtendedError(void) { return 0; }

static inline BOOL fmwin_pick_file(bool save, const char* title, char* out, size_t cap)
{
    char cmd[1024];
    // Quote the title conservatively.
    char safe[256] = "Select a file";
    if (title) {
        size_t j = 0;
        for (size_t i = 0; title[i] && j + 1 < sizeof(safe); ++i)
            if (title[i] != '\'' && title[i] != '\\' && (unsigned char) title[i] >= 0x20) safe[j++] = title[i];
        safe[j] = 0;
    }
    snprintf(cmd, sizeof(cmd), "zenity --file-selection %s --title='%s' 2>/dev/null",
             save ? "--save --confirm-overwrite" : "", safe);
    FILE* p = popen(cmd, "r");
    if (!p) return FALSE;
    char line[PATH_MAX] = {0};
    bool got = fgets(line, sizeof(line), p) != NULL;
    int status = pclose(p);
    if (!got || status != 0) return FALSE;
    line[strcspn(line, "\r\n")] = 0;
    if (!line[0] || strlen(line) + 1 > cap) return FALSE;
    memcpy(out, line, strlen(line) + 1);
    return TRUE;
}
static inline BOOL GetOpenFileNameA(OPENFILENAMEA* o) { return fmwin_pick_file(false, o->lpstrTitle, o->lpstrFile, o->nMaxFile); }
static inline BOOL GetSaveFileNameA(OPENFILENAMEA* o) { return fmwin_pick_file(true, o->lpstrTitle, o->lpstrFile, o->nMaxFile); }
static inline BOOL fmwin_pick_wide(bool save, OPENFILENAMEW* o)
{
    char title[256] = {0}, path[PATH_MAX];
    if (o->lpstrTitle) WideCharToMultiByte(CP_UTF8, 0, o->lpstrTitle, -1, title, sizeof(title), NULL, NULL);
    if (!fmwin_pick_file(save, title[0] ? title : NULL, path, sizeof(path))) return FALSE;
    int need = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    if (need <= 0 || (DWORD) need > o->nMaxFile) return FALSE;
    MultiByteToWideChar(CP_UTF8, 0, path, -1, o->lpstrFile, need);
    return TRUE;
}
static inline BOOL GetOpenFileNameW(OPENFILENAMEW* o) { return fmwin_pick_wide(false, o); }
static inline BOOL GetSaveFileNameW(OPENFILENAMEW* o) { return fmwin_pick_wide(true, o); }
#endif
