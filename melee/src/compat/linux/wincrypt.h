#ifndef FREAK_MELEE_LINUX_WINCRYPT_H
#define FREAK_MELEE_LINUX_WINCRYPT_H
#include <windows.h>
#define CRYPT_STRING_BASE64 1
#define CRYPT_STRING_STRICT 0x20000000
#define CRYPT_STRING_NOCRLF 0x40000000
// Base64 without line breaks only (the one form the client uses). As on
// Windows: with no buffer, *outlen gets the size including the terminator;
// otherwise it gets the characters written.
static inline BOOL CryptBinaryToStringA(const BYTE* in, DWORD len, DWORD flags, char* out, DWORD* outlen)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if ((flags & 0xFFFF) != CRYPT_STRING_BASE64 || !(flags & CRYPT_STRING_NOCRLF)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    DWORD need = (len + 2) / 3 * 4;
    if (!out) { *outlen = need + 1; return TRUE; }
    if (*outlen < need + 1) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    DWORD n = 0;
    for (DWORD i = 0; i < len; i += 3) {
        uint32_t w = (uint32_t) in[i] << 16;
        if (i + 1 < len) w |= (uint32_t) in[i + 1] << 8;
        if (i + 2 < len) w |= in[i + 2];
        out[n++] = alphabet[w >> 18 & 63];
        out[n++] = alphabet[w >> 12 & 63];
        out[n++] = i + 1 < len ? alphabet[w >> 6 & 63] : '=';
        out[n++] = i + 2 < len ? alphabet[w & 63] : '=';
    }
    out[n] = '\0';
    *outlen = n;
    return TRUE;
}
// Strict standard base64 (padding required, no whitespace).
static inline BOOL CryptStringToBinaryA(const char* s, DWORD len, DWORD flags, BYTE* out, DWORD* outlen, DWORD* skip, DWORD* fl)
{
    (void) flags; (void) skip; (void) fl;
    if (len == 0) len = (DWORD) strlen(s);
    if (len % 4) { SetLastError(ERROR_INVALID_DATA); return FALSE; }
    DWORD cap = *outlen, n = 0;
    for (DWORD i = 0; i < len; i += 4) {
        int v[4], pad = 0;
        for (int k = 0; k < 4; ++k) {
            char c = s[i + k];
            if (c >= 'A' && c <= 'Z') v[k] = c - 'A';
            else if (c >= 'a' && c <= 'z') v[k] = c - 'a' + 26;
            else if (c >= '0' && c <= '9') v[k] = c - '0' + 52;
            else if (c == '+') v[k] = 62;
            else if (c == '/') v[k] = 63;
            else if (c == '=' && i + 4 == len && k >= 2) { v[k] = 0; ++pad; }
            else { SetLastError(ERROR_INVALID_DATA); return FALSE; }
        }
        uint32_t w = (uint32_t) v[0] << 18 | (uint32_t) v[1] << 12 | (uint32_t) v[2] << 6 | (uint32_t) v[3];
        BYTE b[3] = {(BYTE) (w >> 16), (BYTE) (w >> 8), (BYTE) w};
        for (int k = 0; k < 3 - pad; ++k) {
            if (out) { if (n >= cap) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; } out[n] = b[k]; }
            ++n;
        }
    }
    *outlen = n;
    return TRUE;
}
// DPAPI has no portable equivalent here: secrets are stored unencrypted (callers
// keep them in a user-only data folder). TODO: use libsecret / a keyfile.
typedef struct { DWORD cbData; BYTE* pbData; } DATA_BLOB;
#define CRYPTPROTECT_UI_FORBIDDEN 1
static inline BOOL fmwin_blob_copy(const DATA_BLOB* in, DATA_BLOB* out)
{
    out->pbData = (BYTE*) malloc(in->cbData ? in->cbData : 1);
    if (!out->pbData) return FALSE;
    memcpy(out->pbData, in->pbData, in->cbData);
    out->cbData = in->cbData;
    return TRUE;
}
static inline BOOL CryptProtectData(DATA_BLOB* in, const WCHAR* desc, DATA_BLOB* ent, void* r, void* prompt, DWORD flags, DATA_BLOB* out)
{
    (void) desc; (void) ent; (void) r; (void) prompt; (void) flags;
    return fmwin_blob_copy(in, out);
}
static inline BOOL CryptUnprotectData(DATA_BLOB* in, WCHAR** desc, DATA_BLOB* ent, void* r, void* prompt, DWORD flags, DATA_BLOB* out)
{
    (void) desc; (void) ent; (void) r; (void) prompt; (void) flags;
    return fmwin_blob_copy(in, out);
}
#endif
