// WinHTTP stub: URL cracking works, but no network transport is implemented on Linux
// yet. Session creation fails, so online features (signaling, news, uploads) report
// failure instead of crashing. TODO: back this with libcurl (HTTP + WebSocket).
#ifndef FREAK_MELEE_LINUX_WINHTTP_H
#define FREAK_MELEE_LINUX_WINHTTP_H
#include <windows.h>

typedef void* HINTERNET;
typedef unsigned short INTERNET_PORT;
typedef int INTERNET_SCHEME;
#define INTERNET_SCHEME_HTTP 1
#define INTERNET_SCHEME_HTTPS 2

typedef struct {
    DWORD dwStructSize;
    WCHAR* lpszScheme; DWORD dwSchemeLength;
    INTERNET_SCHEME nScheme;
    WCHAR* lpszHostName; DWORD dwHostNameLength;
    INTERNET_PORT nPort;
    WCHAR* lpszUserName; DWORD dwUserNameLength;
    WCHAR* lpszPassword; DWORD dwPasswordLength;
    WCHAR* lpszUrlPath; DWORD dwUrlPathLength;
    WCHAR* lpszExtraInfo; DWORD dwExtraInfoLength;
} URL_COMPONENTS;

typedef struct { DWORD_PTR dwResult; DWORD dwError; } WINHTTP_ASYNC_RESULT;
typedef struct { DWORD dwBytesTransferred; int eBufferType; } WINHTTP_WEB_SOCKET_ASYNC_RESULT_UNUSED;
typedef struct { DWORD dwBytesTransferred; int eBufferType; } WINHTTP_WEB_SOCKET_STATUS;
typedef int WINHTTP_WEB_SOCKET_BUFFER_TYPE;
#define WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE 0
#define WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE 1
#define WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE 2
#define WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE 3
#define WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE 4
#define WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS 1000

typedef void (CALLBACK* WINHTTP_STATUS_CALLBACK)(HINTERNET, DWORD_PTR, DWORD, LPVOID, DWORD);
#define WINHTTP_INVALID_STATUS_CALLBACK ((WINHTTP_STATUS_CALLBACK) (intptr_t) -1)

#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#define WINHTTP_NO_PROXY_NAME NULL
#define WINHTTP_NO_PROXY_BYPASS NULL
#define WINHTTP_FLAG_ASYNC 0x10000000
#define WINHTTP_FLAG_SECURE 0x00800000
#define WINHTTP_NO_REFERER NULL
#define WINHTTP_DEFAULT_ACCEPT_TYPES NULL
#define WINHTTP_NO_ADDITIONAL_HEADERS NULL
#define WINHTTP_NO_REQUEST_DATA NULL
#define WINHTTP_NO_HEADER_INDEX NULL
#define WINHTTP_HEADER_NAME_BY_INDEX NULL
#define WINHTTP_ADDREQ_FLAG_ADD 0x20000000
#define WINHTTP_QUERY_STATUS_CODE 19
#define WINHTTP_QUERY_CONTENT_LENGTH 5
#define WINHTTP_OPTION_SECURE_PROTOCOLS 84
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x00000800
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#define WINHTTP_QUERY_ETAG 54
#define WINHTTP_QUERY_FLAG_NUMBER 0x20000000
#define WINHTTP_OPTION_CONTEXT_VALUE 45
#define WINHTTP_OPTION_REDIRECT_POLICY 88
#define WINHTTP_OPTION_REDIRECT_POLICY_NEVER 0
#define WINHTTP_OPTION_DISABLE_FEATURE 63
#define WINHTTP_DISABLE_COOKIES 1
#define WINHTTP_DISABLE_AUTHENTICATION 4
#define WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET 114
#define WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING 0x00000200
#define WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE 0x00400000
#define WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE 0x00020000
#define WINHTTP_CALLBACK_STATUS_READ_COMPLETE 0x00080000
#define WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE 0x00100000
#define WINHTTP_CALLBACK_STATUS_REQUEST_ERROR 0x00200000
#define WINHTTP_CALLBACK_STATUS_SHUTDOWN_COMPLETE 0x01000000
#define WINHTTP_CALLBACK_FLAG_HANDLES 0x00000600
#define WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS 0x07FF0000

static inline HINTERNET WinHttpOpen(const WCHAR* agent, DWORD access, const WCHAR* proxy, const WCHAR* bypass, DWORD flags)
{
    (void) agent; (void) access; (void) proxy; (void) bypass; (void) flags;
    SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    return NULL;
}
static inline BOOL WinHttpCloseHandle(HINTERNET h) { (void) h; return TRUE; }
static inline BOOL WinHttpSetTimeouts(HINTERNET h, int a, int b, int c, int d) { (void) h; (void) a; (void) b; (void) c; (void) d; return FALSE; }
static inline BOOL WinHttpSetOption(HINTERNET h, DWORD o, void* v, DWORD n) { (void) h; (void) o; (void) v; (void) n; return FALSE; }
static inline WINHTTP_STATUS_CALLBACK WinHttpSetStatusCallback(HINTERNET h, WINHTTP_STATUS_CALLBACK cb, DWORD f, DWORD_PTR r)
{ (void) h; (void) cb; (void) f; (void) r; return WINHTTP_INVALID_STATUS_CALLBACK; }
static inline HINTERNET WinHttpConnect(HINTERNET s, const WCHAR* host, INTERNET_PORT port, DWORD r) { (void) s; (void) host; (void) port; (void) r; return NULL; }
static inline HINTERNET WinHttpOpenRequest(HINTERNET c, const WCHAR* verb, const WCHAR* obj, const WCHAR* ver, const WCHAR* ref, const WCHAR** types, DWORD flags)
{ (void) c; (void) verb; (void) obj; (void) ver; (void) ref; (void) types; (void) flags; return NULL; }
static inline BOOL WinHttpAddRequestHeaders(HINTERNET r, const WCHAR* h, DWORD n, DWORD m) { (void) r; (void) h; (void) n; (void) m; return FALSE; }
static inline BOOL WinHttpSendRequest(HINTERNET r, const WCHAR* h, DWORD hn, void* d, DWORD dn, DWORD total, DWORD_PTR ctx)
{ (void) r; (void) h; (void) hn; (void) d; (void) dn; (void) total; (void) ctx; return FALSE; }
static inline BOOL WinHttpReceiveResponse(HINTERNET r, void* x) { (void) r; (void) x; return FALSE; }
static inline BOOL WinHttpQueryHeaders(HINTERNET r, DWORD level, const WCHAR* name, void* buf, DWORD* len, DWORD* idx)
{ (void) r; (void) level; (void) name; (void) buf; (void) len; (void) idx; return FALSE; }
static inline BOOL WinHttpQueryDataAvailable(HINTERNET r, DWORD* n) { (void) r; (void) n; return FALSE; }
static inline BOOL WinHttpReadData(HINTERNET r, void* buf, DWORD n, DWORD* got) { (void) r; (void) buf; (void) n; (void) got; return FALSE; }
static inline BOOL WinHttpWriteData(HINTERNET r, const void* buf, DWORD n, DWORD* put) { (void) r; (void) buf; (void) n; (void) put; return FALSE; }
static inline HINTERNET WinHttpWebSocketCompleteUpgrade(HINTERNET r, DWORD_PTR ctx) { (void) r; (void) ctx; return NULL; }
static inline DWORD WinHttpWebSocketSend(HINTERNET s, WINHTTP_WEB_SOCKET_BUFFER_TYPE t, void* b, DWORD n) { (void) s; (void) t; (void) b; (void) n; return ERROR_INVALID_PARAMETER; }
static inline DWORD WinHttpWebSocketReceive(HINTERNET s, void* b, DWORD n, DWORD* got, WINHTTP_WEB_SOCKET_BUFFER_TYPE* t)
{ (void) s; (void) b; (void) n; (void) got; (void) t; return ERROR_INVALID_PARAMETER; }
static inline DWORD WinHttpWebSocketShutdown(HINTERNET s, unsigned short status, void* reason, DWORD n) { (void) s; (void) status; (void) reason; (void) n; return ERROR_INVALID_PARAMETER; }
static inline DWORD WinHttpWebSocketQueryCloseStatus(HINTERNET s, unsigned short* status, void* reason, DWORD cap, DWORD* n)
{ (void) s; (void) status; (void) reason; (void) cap; (void) n; return ERROR_INVALID_PARAMETER; }

// Splits scheme://host[:port]/path?extra into pointers within the input.
static inline BOOL WinHttpCrackUrl(const WCHAR* url, DWORD len, DWORD flags, URL_COMPONENTS* c)
{
    (void) flags;
    if (!url || !c) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    size_t n = len ? len : wcslen(url);
    const WCHAR* end = url + n;
    const WCHAR* p = wcsstr(url, L"://");
    if (!p || p >= end) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    c->lpszScheme = (WCHAR*) url; c->dwSchemeLength = (DWORD) (p - url);
    c->nScheme = c->dwSchemeLength == 5 && !wcsncmp(url, L"https", 5) ? INTERNET_SCHEME_HTTPS :
                 c->dwSchemeLength == 4 && !wcsncmp(url, L"http", 4) ? INTERNET_SCHEME_HTTP : 0;
    p += 3;
    const WCHAR* host = p;
    while (p < end && *p != L'/' && *p != L':' && *p != L'?') ++p;
    c->lpszHostName = (WCHAR*) host; c->dwHostNameLength = (DWORD) (p - host);
    c->nPort = c->nScheme == INTERNET_SCHEME_HTTPS ? 443 : 80;
    if (p < end && *p == L':') {
        unsigned port = 0;
        for (++p; p < end && *p >= L'0' && *p <= L'9'; ++p) port = port * 10 + (unsigned) (*p - L'0');
        c->nPort = (INTERNET_PORT) port;
    }
    const WCHAR* path = p;
    while (p < end && *p != L'?' && *p != L'#') ++p;
    c->lpszUrlPath = (WCHAR*) path; c->dwUrlPathLength = (DWORD) (p - path);
    c->lpszExtraInfo = (WCHAR*) p; c->dwExtraInfoLength = (DWORD) (end - p);
    c->lpszUserName = c->lpszPassword = NULL; c->dwUserNameLength = c->dwPasswordLength = 0;
    return TRUE;
}
#endif
