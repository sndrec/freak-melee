// WinHTTP on Linux, backed by libcurl. Covers what Freak Melee uses:
//
// - Plain requests (account, community, TURN credentials, reports, uploads).
//   The request body is collected by SendRequest/WriteData and the whole
//   exchange runs inside ReceiveResponse; the response is buffered and handed
//   out by QueryDataAvailable/ReadData.
// - WebSocket upgrades (lobby signaling, chat). These sessions are opened with
//   WINHTTP_FLAG_ASYNC and wait on events set from the status callback. The
//   handshake runs inside ReceiveResponse over a raw curl connection
//   (CONNECT_ONLY=1, so curl only does TCP + TLS) and frames are encoded here,
//   which avoids needing a libcurl built with its optional WebSocket support.
//   Each socket handle gets a worker thread that owns the connection and
//   performs queued receive/send/shutdown operations, reporting completion
//   through the callback just as WinHTTP's thread pool would.
#include <windows.h>
#include <winhttp.h>

#include <curl/curl.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <unistd.h>

enum { FMHTTP_SESSION = 1, FMHTTP_CONNECT, FMHTTP_REQUEST, FMHTTP_SOCKET };

typedef struct fmhttp {
    int kind;
    struct fmhttp* parent;
    WINHTTP_STATUS_CALLBACK callback;
    DWORD_PTR context;

    // session
    bool async;
    char agent[128];
    long connect_ms, receive_ms;

    // connection
    char host[256];
    unsigned port;

    // request
    char verb[16];
    char* path;
    bool secure, upgrade;
    struct curl_slist* headers;
    bool has_content_type;
    unsigned char* body;
    size_t body_len, body_cap;
    CURL* curl;
    long status;
    bool responded;
    unsigned char* response;
    size_t response_len, response_cap, response_pos;
    char etag[128];
    long long content_length;

    // websocket
    pthread_t thread;
    bool thread_started;
    pthread_mutex_t lock;
    bool stop;
    unsigned char* recv_buffer;
    size_t recv_size;
    bool recv_pending;
    const unsigned char* send_buffer;
    size_t send_size;
    unsigned send_flags;
    bool send_pending;
    bool shutdown_pending;
    unsigned char shutdown_payload[125];
    size_t shutdown_len;
    unsigned short close_status;
    char close_reason[123];
    size_t close_reason_len;
    bool close_received;
    bool send_continuing;      // previous send was a fragment
    unsigned char* rx;         // bytes read from the connection, not yet parsed
    size_t rx_len, rx_cap;
    bool in_frame, frame_fin;
    int frame_op, message_op;
    uint64_t frame_left;
    unsigned char control[125];
    size_t control_len;
} fmhttp;

static pthread_once_t fmhttp_once = PTHREAD_ONCE_INIT;
static void fmhttp_global_init(void) { curl_global_init(CURL_GLOBAL_DEFAULT); }

static fmhttp* fmhttp_new(int kind, fmhttp* parent)
{
    fmhttp* h = calloc(1, sizeof(*h));
    if (!h) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return NULL; }
    h->kind = kind;
    h->parent = parent;
    h->content_length = -1;
    pthread_mutex_init(&h->lock, NULL);
    if (parent) {
        // Callbacks set on a parent apply to its children, as in WinHTTP.
        h->callback = parent->callback;
        h->context = parent->context;
    }
    return h;
}

static fmhttp* fmhttp_cast(HINTERNET handle, int kind)
{
    fmhttp* h = (fmhttp*) handle;
    if (!h || (kind && h->kind != kind)) {
        SetLastError(6 /* ERROR_INVALID_HANDLE */);
        return NULL;
    }
    return h;
}

static fmhttp* fmhttp_session_of(fmhttp* h)
{
    while (h && h->kind != FMHTTP_SESSION) h = h->parent;
    return h;
}

static void fmhttp_notify(fmhttp* h, DWORD status, void* info, DWORD size)
{
    pthread_mutex_lock(&h->lock);
    WINHTTP_STATUS_CALLBACK cb = h->callback;
    DWORD_PTR context = h->context;
    pthread_mutex_unlock(&h->lock);
    if (cb && cb != WINHTTP_INVALID_STATUS_CALLBACK) cb((HINTERNET) h, context, status, info, size);
}

static void fmhttp_notify_error(fmhttp* h, DWORD error)
{
    WINHTTP_ASYNC_RESULT result = { 0, error };
    fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_REQUEST_ERROR, &result, sizeof(result));
}

// Wide (UTF-32) to UTF-8, -1 length means NUL terminated. Caller frees.
static char* fmhttp_utf8(const WCHAR* text, int length)
{
    if (!text) return NULL;
    if (length < 0) length = (int) wcslen(text);
    int bytes = WideCharToMultiByte(CP_UTF8, 0, text, length, NULL, 0, NULL, NULL);
    char* out = malloc((size_t) bytes + 1);
    if (!out) return NULL;
    if (bytes) WideCharToMultiByte(CP_UTF8, 0, text, length, out, bytes, NULL, NULL);
    out[bytes] = 0;
    return out;
}

static DWORD fmhttp_error_from_curl(CURLcode code)
{
    switch (code) {
    case CURLE_COULDNT_RESOLVE_HOST:
    case CURLE_COULDNT_RESOLVE_PROXY: return ERROR_WINHTTP_NAME_NOT_RESOLVED;
    case CURLE_COULDNT_CONNECT: return ERROR_WINHTTP_CANNOT_CONNECT;
    case CURLE_OPERATION_TIMEDOUT: return ERROR_WINHTTP_TIMEOUT;
    case CURLE_SSL_CONNECT_ERROR:
    case CURLE_PEER_FAILED_VERIFICATION:
    case CURLE_SSL_CERTPROBLEM:
    case CURLE_SSL_CIPHER:
    case CURLE_SSL_CACERT_BADFILE: return ERROR_WINHTTP_SECURE_FAILURE;
    case CURLE_OUT_OF_MEMORY: return ERROR_NOT_ENOUGH_MEMORY;
    default: return ERROR_WINHTTP_CONNECTION_ERROR;
    }
}

// libcurl only reads CURL_CA_BUNDLE in the curl tool, so point it at the
// system bundle ourselves. Distros put it in different places.
static const char* fmhttp_ca_bundle(void)
{
    const char* env = getenv("SSL_CERT_FILE");
    if (env && *env) return env;
    env = getenv("CURL_CA_BUNDLE");
    if (env && *env) return env;
    static const char* const paths[] = {
        "/etc/ssl/certs/ca-certificates.crt",  // Arch/SteamOS, Debian, NixOS
        "/etc/pki/tls/certs/ca-bundle.crt",    // Fedora
        "/etc/ssl/ca-bundle.pem",              // openSUSE
        "/etc/ssl/cert.pem",
    };
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i)
        if (access(paths[i], R_OK) == 0) return paths[i];
    return NULL;
}

// ---- handles ---------------------------------------------------------------

HINTERNET WinHttpOpen(const WCHAR* agent, DWORD access, const WCHAR* proxy, const WCHAR* bypass, DWORD flags)
{
    (void) access; (void) proxy; (void) bypass;
    pthread_once(&fmhttp_once, fmhttp_global_init);
    fmhttp* h = fmhttp_new(FMHTTP_SESSION, NULL);
    if (!h) return NULL;
    h->async = (flags & WINHTTP_FLAG_ASYNC) != 0;
    h->connect_ms = 60000;
    h->receive_ms = 30000;
    char* name = fmhttp_utf8(agent, -1);
    if (name) { snprintf(h->agent, sizeof(h->agent), "%s", name); free(name); }
    return h;
}

BOOL WinHttpSetTimeouts(HINTERNET handle, int resolve, int connect, int send, int receive)
{
    (void) resolve; (void) send;
    fmhttp* h = fmhttp_session_of(fmhttp_cast(handle, 0));
    if (!h) return FALSE;
    if (connect > 0) h->connect_ms = connect;
    if (receive > 0) h->receive_ms = receive;
    return TRUE;
}

BOOL WinHttpSetOption(HINTERNET handle, DWORD option, void* value, DWORD size)
{
    fmhttp* h = fmhttp_cast(handle, 0);
    if (!h) return FALSE;
    switch (option) {
    case WINHTTP_OPTION_CONTEXT_VALUE:
        if (!value || size < sizeof(DWORD_PTR)) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
        pthread_mutex_lock(&h->lock);
        memcpy(&h->context, value, sizeof(DWORD_PTR));
        pthread_mutex_unlock(&h->lock);
        return TRUE;
    case WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET:
        if (h->kind != FMHTTP_REQUEST) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
        h->upgrade = true;
        return TRUE;
    case WINHTTP_OPTION_REDIRECT_POLICY:    // curl never follows redirects unless asked
    case WINHTTP_OPTION_DISABLE_FEATURE:    // and has no cookie engine or auth by default
    case WINHTTP_OPTION_SECURE_PROTOCOLS:   // modern curl negotiates TLS 1.2+ already
        return TRUE;
    default:
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
}

WINHTTP_STATUS_CALLBACK WinHttpSetStatusCallback(HINTERNET handle, WINHTTP_STATUS_CALLBACK cb, DWORD flags, DWORD_PTR reserved)
{
    (void) flags; (void) reserved;
    fmhttp* h = fmhttp_cast(handle, 0);
    if (!h) return WINHTTP_INVALID_STATUS_CALLBACK;
    pthread_mutex_lock(&h->lock);
    WINHTTP_STATUS_CALLBACK previous = h->callback;
    h->callback = cb;
    pthread_mutex_unlock(&h->lock);
    return previous;
}

HINTERNET WinHttpConnect(HINTERNET session, const WCHAR* host, INTERNET_PORT port, DWORD reserved)
{
    (void) reserved;
    fmhttp* s = fmhttp_cast(session, FMHTTP_SESSION);
    if (!s || !host) { SetLastError(ERROR_INVALID_PARAMETER); return NULL; }
    char* name = fmhttp_utf8(host, -1);
    if (!name || !*name || strlen(name) >= sizeof(s->host)) {
        free(name);
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    fmhttp* h = fmhttp_new(FMHTTP_CONNECT, s);
    if (!h) { free(name); return NULL; }
    snprintf(h->host, sizeof(h->host), "%s", name);
    free(name);
    h->port = port;
    return h;
}

HINTERNET WinHttpOpenRequest(HINTERNET connection, const WCHAR* verb, const WCHAR* object, const WCHAR* version,
                             const WCHAR* referrer, const WCHAR** types, DWORD flags)
{
    (void) version; (void) referrer; (void) types;
    fmhttp* c = fmhttp_cast(connection, FMHTTP_CONNECT);
    if (!c) return NULL;
    fmhttp* h = fmhttp_new(FMHTTP_REQUEST, c);
    if (!h) return NULL;
    char* method = fmhttp_utf8(verb ? verb : L"GET", -1);
    snprintf(h->verb, sizeof(h->verb), "%s", method ? method : "GET");
    free(method);
    h->path = fmhttp_utf8(object && *object ? object : L"/", -1);
    h->secure = (flags & WINHTTP_FLAG_SECURE) != 0;
    if (!h->path) { WinHttpCloseHandle(h); SetLastError(ERROR_NOT_ENOUGH_MEMORY); return NULL; }
    return h;
}

// Header blocks are "Name: value\r\nName: value\r\n" (wide).
static BOOL fmhttp_add_headers(fmhttp* h, const WCHAR* headers, DWORD length)
{
    if (!headers) return TRUE;
    char* text = fmhttp_utf8(headers, length == (DWORD) -1 ? -1 : (int) length);
    if (!text) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return FALSE; }
    char* save = NULL;
    for (char* line = strtok_r(text, "\r\n", &save); line; line = strtok_r(NULL, "\r\n", &save)) {
        if (!*line) continue;
        if (!strncasecmp(line, "Content-Type:", 13)) h->has_content_type = true;
        struct curl_slist* next = curl_slist_append(h->headers, line);
        if (!next) { free(text); SetLastError(ERROR_NOT_ENOUGH_MEMORY); return FALSE; }
        h->headers = next;
    }
    // The header block may hold secrets (auth tokens, lobby passwords).
    SecureZeroMemory(text, strlen(text));
    free(text);
    return TRUE;
}

BOOL WinHttpAddRequestHeaders(HINTERNET request, const WCHAR* headers, DWORD length, DWORD modifiers)
{
    (void) modifiers;
    fmhttp* h = fmhttp_cast(request, FMHTTP_REQUEST);
    return h && fmhttp_add_headers(h, headers, length);
}

static BOOL fmhttp_append_body(fmhttp* h, const void* data, size_t size)
{
    if (!size) return TRUE;
    if (h->body_len + size > h->body_cap) {
        size_t cap = h->body_cap ? h->body_cap : 4096;
        while (cap < h->body_len + size) cap *= 2;
        unsigned char* grown = realloc(h->body, cap);
        if (!grown) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return FALSE; }
        h->body = grown;
        h->body_cap = cap;
    }
    memcpy(h->body + h->body_len, data, size);
    h->body_len += size;
    return TRUE;
}

BOOL WinHttpSendRequest(HINTERNET request, const WCHAR* headers, DWORD headers_length, void* data, DWORD data_length,
                        DWORD total_length, DWORD_PTR context)
{
    (void) total_length;
    fmhttp* h = fmhttp_cast(request, FMHTTP_REQUEST);
    if (!h) return FALSE;
    if (h->curl || h->responded) { SetLastError(ERROR_WINHTTP_INCORRECT_HANDLE_STATE); return FALSE; }
    if (!fmhttp_add_headers(h, headers, headers_length)) return FALSE;
    if (data && data_length && !fmhttp_append_body(h, data, data_length)) return FALSE;
    if (context) {
        pthread_mutex_lock(&h->lock);
        h->context = context;
        pthread_mutex_unlock(&h->lock);
    }
    if (fmhttp_session_of(h)->async) fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE, NULL, 0);
    return TRUE;
}

BOOL WinHttpWriteData(HINTERNET request, const void* buffer, DWORD size, DWORD* written)
{
    fmhttp* h = fmhttp_cast(request, FMHTTP_REQUEST);
    if (!h) return FALSE;
    if (h->responded) { SetLastError(ERROR_WINHTTP_INCORRECT_HANDLE_STATE); return FALSE; }
    if (!fmhttp_append_body(h, buffer, size)) return FALSE;
    if (written) *written = size;
    if (fmhttp_session_of(h)->async) fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE, &size, sizeof(size));
    return TRUE;
}

static size_t fmhttp_write_cb(char* data, size_t one, size_t count, void* user)
{
    fmhttp* h = user;
    size_t size = one * count;
    if (h->response_len + size > h->response_cap) {
        size_t cap = h->response_cap ? h->response_cap : 16384;
        while (cap < h->response_len + size) cap *= 2;
        unsigned char* grown = realloc(h->response, cap);
        if (!grown) return 0;
        h->response = grown;
        h->response_cap = cap;
    }
    memcpy(h->response + h->response_len, data, size);
    h->response_len += size;
    return size;
}

static size_t fmhttp_header_cb(char* data, size_t one, size_t count, void* user)
{
    fmhttp* h = user;
    size_t size = one * count;
    if (size >= 5 && !memcmp(data, "HTTP/", 5)) {
        // A new response (e.g. after 100 Continue): forget earlier headers.
        h->etag[0] = 0;
        h->content_length = -1;
        return size;
    }
    char line[512];
    size_t n = size < sizeof(line) - 1 ? size : sizeof(line) - 1;
    memcpy(line, data, n);
    while (n && (line[n - 1] == '\r' || line[n - 1] == '\n')) --n;
    line[n] = 0;
    char* value = strchr(line, ':');
    if (!value) return size;
    *value++ = 0;
    while (*value == ' ' || *value == '\t') ++value;
    if (!strcasecmp(line, "ETag")) snprintf(h->etag, sizeof(h->etag), "%s", value);
    else if (!strcasecmp(line, "Content-Length")) h->content_length = strtoll(value, NULL, 10);
    return size;
}

static void fmhttp_debug(fmhttp* h, CURLcode result, long status)
{
    if (!getenv("FM_HTTP_DEBUG")) return;
    fmhttp* c = h->parent;
    if (result != CURLE_OK)
        fprintf(stderr, "[winhttp] %s %s:%u%s failed: %s\n", h->verb, c->host, c->port, h->path, curl_easy_strerror(result));
    else
        fprintf(stderr, "[winhttp] %s %s:%u%s%s -> %ld\n", h->verb, c->host, c->port, h->path,
                h->upgrade ? " (websocket)" : "", status);
}

static CURL* fmhttp_easy(fmhttp* session, const char* url)
{
    CURL* curl = curl_easy_init();
    if (!curl) return NULL;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    if (session->agent[0]) curl_easy_setopt(curl, CURLOPT_USERAGENT, session->agent);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, session->connect_ms);
    // WinHTTP's receive timeout is per read, not per transfer: stall detection.
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, (session->receive_ms + 999) / 1000);
    const char* ca = fmhttp_ca_bundle();
    if (ca) curl_easy_setopt(curl, CURLOPT_CAINFO, ca);
    return curl;
}

static void fmhttp_wait_socket(CURL* curl, short events, int timeout_ms)
{
    curl_socket_t fd = CURL_SOCKET_BAD;
    if (curl_easy_getinfo(curl, CURLINFO_ACTIVESOCKET, &fd) != CURLE_OK || fd == CURL_SOCKET_BAD) {
        if (timeout_ms > 0) Sleep((DWORD) timeout_ms);
        return;
    }
    struct pollfd p = { .fd = fd, .events = events };
    poll(&p, 1, timeout_ms);
}

static CURLcode fmhttp_send_raw(CURL* curl, const void* data, size_t size, uint64_t timeout_ms)
{
    uint64_t deadline = GetTickCount64() + timeout_ms;
    size_t offset = 0;
    while (offset < size) {
        size_t sent = 0;
        CURLcode result = curl_easy_send(curl, (const char*) data + offset, size - offset, &sent);
        if (result == CURLE_AGAIN) {
            if (GetTickCount64() >= deadline) return CURLE_OPERATION_TIMEDOUT;
            fmhttp_wait_socket(curl, POLLOUT, 10);
            continue;
        }
        if (result != CURLE_OK) return result;
        offset += sent;
    }
    return CURLE_OK;
}

// Reads whatever is available into h->rx. 1: got bytes, 0: nothing yet, <0: closed/error.
static int fmhttp_ws_fill(fmhttp* h, CURLcode* error)
{
    if (h->rx_cap - h->rx_len < 16384) {
        size_t cap = h->rx_cap ? h->rx_cap * 2 : 65536;
        unsigned char* grown = realloc(h->rx, cap);
        if (!grown) { *error = CURLE_OUT_OF_MEMORY; return -1; }
        h->rx = grown;
        h->rx_cap = cap;
    }
    size_t got = 0;
    CURLcode result = curl_easy_recv(h->curl, h->rx + h->rx_len, h->rx_cap - h->rx_len, &got);
    if (result == CURLE_AGAIN) return 0;
    if (result != CURLE_OK || got == 0) { *error = result == CURLE_OK ? CURLE_GOT_NOTHING : result; return -1; }
    h->rx_len += got;
    return 1;
}

static void fmhttp_rx_consume(fmhttp* h, size_t n)
{
    memmove(h->rx, h->rx + n, h->rx_len - n);
    h->rx_len -= n;
}

static const char fmhttp_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static BOOL fmhttp_ws_handshake(fmhttp* h)
{
    fmhttp* connection = h->parent;
    fmhttp* session = connection->parent;
    char url[300];
    snprintf(url, sizeof(url), "%s://%s:%u/", h->secure ? "https" : "http", connection->host, connection->port);
    CURL* curl = fmhttp_easy(session, url);
    if (!curl) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return FALSE; }
    curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 1L);  // TCP + TLS only; we speak HTTP/1.1 ourselves
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long) CURL_HTTP_VERSION_1_1);
    CURLcode result = curl_easy_perform(curl);
    if (result != CURLE_OK) {
        curl_easy_cleanup(curl);
        fmhttp_debug(h, result, 0);
        SetLastError(fmhttp_error_from_curl(result));
        return FALSE;
    }

    unsigned char nonce[16];
    if (getrandom(nonce, sizeof(nonce), 0) != (ssize_t) sizeof(nonce))
        for (size_t i = 0; i < sizeof(nonce); ++i) nonce[i] = (unsigned char) rand();
    char key[25];
    for (int i = 0, o = 0; i < 16; i += 3) {
        unsigned v = (unsigned) nonce[i] << 16 | (i + 1 < 16 ? (unsigned) nonce[i + 1] << 8 : 0) | (i + 2 < 16 ? nonce[i + 2] : 0);
        key[o++] = fmhttp_b64[(v >> 18) & 63];
        key[o++] = fmhttp_b64[(v >> 12) & 63];
        key[o++] = i + 1 < 16 ? fmhttp_b64[(v >> 6) & 63] : '=';
        key[o++] = i + 2 < 16 ? fmhttp_b64[v & 63] : '=';
    }
    key[24] = 0;

    size_t extra = 0;
    for (struct curl_slist* l = h->headers; l; l = l->next) extra += strlen(l->data) + 2;
    size_t size = strlen(h->path) + strlen(connection->host) + strlen(session->agent) + extra + 512;
    char* request = malloc(size);
    if (!request) { curl_easy_cleanup(curl); SetLastError(ERROR_NOT_ENOUGH_MEMORY); return FALSE; }
    char host[300];
    if (connection->port == (h->secure ? 443 : 80)) snprintf(host, sizeof(host), "%s", connection->host);
    else snprintf(host, sizeof(host), "%s:%u", connection->host, connection->port);
    int n = snprintf(request, size,
        "GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n",
        h->path, host, key);
    if (session->agent[0]) n += snprintf(request + n, size - (size_t) n, "User-Agent: %s\r\n", session->agent);
    for (struct curl_slist* l = h->headers; l; l = l->next) n += snprintf(request + n, size - (size_t) n, "%s\r\n", l->data);
    n += snprintf(request + n, size - (size_t) n, "\r\n");
    result = fmhttp_send_raw(curl, request, (size_t) n, (uint64_t) session->connect_ms);
    SecureZeroMemory(request, (size_t) n);  // carries auth headers
    free(request);

    // Read the response head; anything after it is already WebSocket data.
    h->curl = curl;
    uint64_t deadline = GetTickCount64() + (uint64_t) session->connect_ms + (uint64_t) session->receive_ms;
    char* end = NULL;
    while (result == CURLE_OK) {
        int got = fmhttp_ws_fill(h, &result);
        if (got < 0) break;
        if (h->rx_len >= 4) {
            for (size_t i = 0; i + 3 < h->rx_len; ++i)
                if (!memcmp(h->rx + i, "\r\n\r\n", 4)) { end = (char*) h->rx + i + 4; break; }
        }
        if (end) break;
        if (h->rx_len > 16384) { result = CURLE_WEIRD_SERVER_REPLY; break; }
        if (GetTickCount64() >= deadline) { result = CURLE_OPERATION_TIMEDOUT; break; }
        if (!got) fmhttp_wait_socket(curl, POLLIN, 10);
    }
    long status = 0;
    if (end && sscanf((const char*) h->rx, "HTTP/%*u.%*u %ld", &status) != 1) result = CURLE_WEIRD_SERVER_REPLY;
    if (result != CURLE_OK || !end) {
        if (result == CURLE_OK) result = CURLE_WEIRD_SERVER_REPLY;
        h->curl = NULL;
        h->rx_len = 0;
        curl_easy_cleanup(curl);
        fmhttp_debug(h, result, 0);
        SetLastError(fmhttp_error_from_curl(result));
        return FALSE;
    }
    fmhttp_rx_consume(h, (size_t) (end - (char*) h->rx));
    h->status = status;
    h->responded = true;
    if (status != 101) {
        // A refused upgrade (e.g. 423 for a wrong lobby password) is still a
        // response; callers read its status like WinHTTP's.
        h->curl = NULL;
        h->rx_len = 0;
        curl_easy_cleanup(curl);
    }
    fmhttp_debug(h, CURLE_OK, status);
    return TRUE;
}

BOOL WinHttpReceiveResponse(HINTERNET request, void* reserved)
{
    (void) reserved;
    fmhttp* h = fmhttp_cast(request, FMHTTP_REQUEST);
    if (!h) return FALSE;
    if (h->curl || h->responded) { SetLastError(ERROR_WINHTTP_INCORRECT_HANDLE_STATE); return FALSE; }
    fmhttp* connection = h->parent;
    fmhttp* session = connection->parent;

    if (h->upgrade) {
        BOOL ok = fmhttp_ws_handshake(h);
        if (ok && session->async) fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE, NULL, 0);
        return ok;
    }
    const char* scheme = h->secure ? "https" : "http";
    size_t url_size = strlen(scheme) + strlen(connection->host) + strlen(h->path) + 16;
    char* url = malloc(url_size);
    if (!url) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return FALSE; }
    snprintf(url, url_size, "%s://%s:%u%s%s", scheme, connection->host, connection->port,
             h->path[0] == '/' ? "" : "/", h->path);

    CURL* curl = fmhttp_easy(session, url);
    free(url);
    if (!curl) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return FALSE; }

    // Match WinHTTP, which never adds these on its own.
    struct curl_slist* extra = curl_slist_append(h->headers, "Expect:");
    if (extra) h->headers = extra;
    if (!h->has_content_type && !strcmp(h->verb, "POST")) {
        extra = curl_slist_append(h->headers, "Content-Type:");
        if (extra) h->headers = extra;
    }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, h->headers);
    if (!strcmp(h->verb, "POST")) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t) h->body_len);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, h->body_len ? (const char*) h->body : "");
    } else if (!strcmp(h->verb, "HEAD")) {
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    } else if (strcmp(h->verb, "GET") != 0) {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, h->verb);
        if (h->body_len) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t) h->body_len);
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, (const char*) h->body);
        }
    }
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, fmhttp_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, h);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, fmhttp_header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, h);

    CURLcode result = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    if (result != CURLE_OK) {
        fmhttp_debug(h, result, 0);
        SetLastError(fmhttp_error_from_curl(result));
        return FALSE;
    }
    h->status = status;
    h->responded = true;
    fmhttp_debug(h, CURLE_OK, status);
    if (session->async) fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE, NULL, 0);
    return TRUE;
}

static BOOL fmhttp_put_number(void* buffer, DWORD* length, long long value)
{
    if (!buffer || !length || *length < sizeof(DWORD)) {
        if (length) *length = sizeof(DWORD);
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }
    DWORD v = (DWORD) value;
    memcpy(buffer, &v, sizeof(v));
    *length = sizeof(DWORD);
    return TRUE;
}

static BOOL fmhttp_put_string(void* buffer, DWORD* length, const char* text)
{
    size_t chars = strlen(text);
    DWORD needed = (DWORD) ((chars + 1) * sizeof(WCHAR));
    if (!buffer || !length || *length < needed) {
        if (length) *length = needed;
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }
    int written = MultiByteToWideChar(CP_UTF8, 0, text, -1, (WCHAR*) buffer, (int) (*length / sizeof(WCHAR)));
    if (written <= 0) { SetLastError(ERROR_INVALID_DATA); return FALSE; }
    *length = (DWORD) ((written - 1) * sizeof(WCHAR));  // excludes the terminator, as WinHTTP does
    return TRUE;
}

BOOL WinHttpQueryHeaders(HINTERNET request, DWORD level, const WCHAR* name, void* buffer, DWORD* length, DWORD* index)
{
    (void) name; (void) index;
    fmhttp* h = fmhttp_cast(request, FMHTTP_REQUEST);
    if (!h) return FALSE;
    if (!h->responded) { SetLastError(ERROR_WINHTTP_INCORRECT_HANDLE_STATE); return FALSE; }
    bool number = (level & WINHTTP_QUERY_FLAG_NUMBER) != 0;
    char text[32];
    switch (level & 0xffff) {
    case WINHTTP_QUERY_STATUS_CODE:
        if (number) return fmhttp_put_number(buffer, length, h->status);
        snprintf(text, sizeof(text), "%ld", h->status);
        return fmhttp_put_string(buffer, length, text);
    case WINHTTP_QUERY_CONTENT_LENGTH:
        if (h->content_length < 0) break;
        if (number) return fmhttp_put_number(buffer, length, h->content_length);
        snprintf(text, sizeof(text), "%lld", h->content_length);
        return fmhttp_put_string(buffer, length, text);
    case WINHTTP_QUERY_ETAG:
        if (!h->etag[0] || number) break;
        return fmhttp_put_string(buffer, length, h->etag);
    }
    SetLastError(ERROR_WINHTTP_HEADER_NOT_FOUND);
    return FALSE;
}

BOOL WinHttpQueryDataAvailable(HINTERNET request, DWORD* available)
{
    fmhttp* h = fmhttp_cast(request, FMHTTP_REQUEST);
    if (!h) return FALSE;
    if (!h->responded) { SetLastError(ERROR_WINHTTP_INCORRECT_HANDLE_STATE); return FALSE; }
    size_t left = h->response_len - h->response_pos;
    if (available) *available = (DWORD) (left > 0x7fffffff ? 0x7fffffff : left);
    return TRUE;
}

BOOL WinHttpReadData(HINTERNET request, void* buffer, DWORD size, DWORD* read)
{
    fmhttp* h = fmhttp_cast(request, FMHTTP_REQUEST);
    if (!h) return FALSE;
    if (!h->responded) { SetLastError(ERROR_WINHTTP_INCORRECT_HANDLE_STATE); return FALSE; }
    size_t left = h->response_len - h->response_pos;
    size_t n = size < left ? size : left;
    if (n) memcpy(buffer, h->response + h->response_pos, n);
    h->response_pos += n;
    if (read) *read = (DWORD) n;
    return TRUE;
}

// ---- WebSocket ---------------------------------------------------------------

static CURLcode fmhttp_ws_send_frame(fmhttp* h, int opcode, bool fin, const unsigned char* data, size_t size)
{
    unsigned char* frame = malloc(size + 14);
    if (!frame) return CURLE_OUT_OF_MEMORY;
    size_t n = 0;
    frame[n++] = (unsigned char) ((fin ? 0x80 : 0) | opcode);
    if (size < 126) {
        frame[n++] = (unsigned char) (0x80 | size);
    } else if (size <= 0xffff) {
        frame[n++] = 0x80 | 126;
        frame[n++] = (unsigned char) (size >> 8);
        frame[n++] = (unsigned char) size;
    } else {
        frame[n++] = 0x80 | 127;
        for (int i = 7; i >= 0; --i) frame[n++] = (unsigned char) ((uint64_t) size >> (i * 8));
    }
    unsigned char mask[4];
    if (getrandom(mask, sizeof(mask), 0) != (ssize_t) sizeof(mask))
        for (int i = 0; i < 4; ++i) mask[i] = (unsigned char) rand();
    memcpy(frame + n, mask, 4);
    n += 4;
    for (size_t i = 0; i < size; ++i) frame[n + i] = data[i] ^ mask[i & 3];
    CURLcode result = fmhttp_send_raw(h->curl, frame, n + size, 10000);
    SecureZeroMemory(frame, n + size);
    free(frame);
    return result;
}

// Parses frames from h->rx into the pending receive buffer. Returns 1 when the
// receive completed (callback delivered), 0 when more bytes are needed, and -1
// on a protocol error.
static int fmhttp_ws_deliver(fmhttp* h, unsigned char* buffer, size_t capacity)
{
    for (;;) {
        if (!h->in_frame) {
            if (h->rx_len < 2) return 0;
            const unsigned char* p = h->rx;
            bool fin = (p[0] & 0x80) != 0;
            int op = p[0] & 0x0f;
            if (p[1] & 0x80) return -1;  // servers must not mask
            uint64_t length = p[1] & 0x7f;
            size_t header = 2;
            if (length == 126) {
                if (h->rx_len < 4) return 0;
                length = (uint64_t) p[2] << 8 | p[3];
                header = 4;
            } else if (length == 127) {
                if (h->rx_len < 10) return 0;
                length = 0;
                for (int i = 0; i < 8; ++i) length = length << 8 | p[2 + i];
                header = 10;
            }
            if (op >= 8 && (length > 125 || !fin)) return -1;
            if (op == 0 && !h->message_op) return -1;
            if ((op == 1 || op == 2) && h->message_op) return -1;
            if (op != 0 && op != 1 && op != 2 && op != 8 && op != 9 && op != 10) return -1;
            fmhttp_rx_consume(h, header);
            h->in_frame = true;
            h->frame_fin = fin;
            h->frame_op = op;
            h->frame_left = length;
            h->control_len = 0;
            if (op == 1 || op == 2) h->message_op = op;
        }

        if (h->frame_op >= 8) {
            size_t n = h->frame_left < h->rx_len ? (size_t) h->frame_left : h->rx_len;
            memcpy(h->control + h->control_len, h->rx, n);
            h->control_len += n;
            h->frame_left -= n;
            fmhttp_rx_consume(h, n);
            if (h->frame_left) return 0;
            h->in_frame = false;
            if (h->frame_op == 9) {
                // Answer pings ourselves, as WinHTTP does.
                fmhttp_ws_send_frame(h, 10, true, h->control, h->control_len);
                continue;
            }
            if (h->frame_op == 10) continue;
            pthread_mutex_lock(&h->lock);
            h->close_received = true;
            h->close_status = h->control_len >= 2 ? (unsigned short) (h->control[0] << 8 | h->control[1]) : 1005;
            h->close_reason_len = h->control_len > 2 ? h->control_len - 2 : 0;
            memcpy(h->close_reason, h->control + 2, h->close_reason_len);
            h->recv_pending = false;
            pthread_mutex_unlock(&h->lock);
            WINHTTP_WEB_SOCKET_STATUS status = { 0, WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE };
            fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_READ_COMPLETE, &status, sizeof(status));
            return 1;
        }

        // Data: hand over a whole frame when it fits, else fill the buffer.
        size_t want = h->frame_left < capacity ? (size_t) h->frame_left : capacity;
        if (h->rx_len < want) return 0;
        memcpy(buffer, h->rx, want);
        fmhttp_rx_consume(h, want);
        h->frame_left -= want;
        bool done = h->frame_left == 0;
        bool complete = done && h->frame_fin;
        if (done) h->in_frame = false;
        bool text = h->message_op == 1;
        if (complete) h->message_op = 0;
        WINHTTP_WEB_SOCKET_STATUS status = {
            (DWORD) want,
            text ? (complete ? WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE : WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE)
                 : (complete ? WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE : WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE),
        };
        pthread_mutex_lock(&h->lock);
        h->recv_pending = false;
        pthread_mutex_unlock(&h->lock);
        fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_READ_COMPLETE, &status, sizeof(status));
        return 1;
    }
}

static void* fmhttp_ws_thread(void* arg)
{
    fmhttp* h = arg;
    bool broken = false;
    for (;;) {
        pthread_mutex_lock(&h->lock);
        bool stop = h->stop;
        bool send = h->send_pending, shutdown = h->shutdown_pending, recv = h->recv_pending;
        const unsigned char* send_buffer = h->send_buffer;
        size_t send_size = h->send_size;
        unsigned send_flags = h->send_flags;
        unsigned char* recv_buffer = h->recv_buffer;
        size_t recv_size = h->recv_size;
        pthread_mutex_unlock(&h->lock);
        if (stop) break;

        bool busy = false;
        if (send) {
            bool text = (send_flags & 1) != 0, fragment = (send_flags & 2) != 0;
            CURLcode result = broken ? CURLE_SEND_ERROR
                : fmhttp_ws_send_frame(h, h->send_continuing ? 0 : (text ? 1 : 2), !fragment, send_buffer, send_size);
            h->send_continuing = fragment;
            pthread_mutex_lock(&h->lock);
            h->send_pending = false;
            pthread_mutex_unlock(&h->lock);
            if (result == CURLE_OK) {
                WINHTTP_WEB_SOCKET_STATUS status = { (DWORD) send_size, 0 };
                fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE, &status, sizeof(status));
            } else {
                broken = true;
                fmhttp_notify_error(h, fmhttp_error_from_curl(result));
            }
            busy = true;
        }
        if (shutdown) {
            CURLcode result = broken ? CURLE_SEND_ERROR
                : fmhttp_ws_send_frame(h, 8, true, h->shutdown_payload, h->shutdown_len);
            pthread_mutex_lock(&h->lock);
            h->shutdown_pending = false;
            pthread_mutex_unlock(&h->lock);
            if (result == CURLE_OK) fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_SHUTDOWN_COMPLETE, NULL, 0);
            else fmhttp_notify_error(h, fmhttp_error_from_curl(result));
            busy = true;
        }
        if (recv && !broken) {
            int delivered = fmhttp_ws_deliver(h, recv_buffer, recv_size);
            if (delivered > 0) continue;
            CURLcode error = CURLE_OK;
            int got = delivered < 0 ? -1 : fmhttp_ws_fill(h, &error);
            if (got > 0) continue;
            if (got < 0) {
                broken = true;
                pthread_mutex_lock(&h->lock);
                h->recv_pending = false;
                pthread_mutex_unlock(&h->lock);
                fmhttp_notify_error(h, delivered < 0 ? ERROR_INVALID_DATA
                    : error == CURLE_GOT_NOTHING ? ERROR_CONNECTION_ABORTED : fmhttp_error_from_curl(error));
                continue;
            }
            fmhttp_wait_socket(h->curl, POLLIN, busy ? 0 : 5);
            continue;
        }
        if (!busy) Sleep(2);
    }
    return NULL;
}

HINTERNET WinHttpWebSocketCompleteUpgrade(HINTERNET request, DWORD_PTR context)
{
    fmhttp* r = fmhttp_cast(request, FMHTTP_REQUEST);
    if (!r) return NULL;
    if (!r->curl) { SetLastError(ERROR_WINHTTP_INCORRECT_HANDLE_STATE); return NULL; }
    fmhttp* h = fmhttp_new(FMHTTP_SOCKET, r);
    if (!h) return NULL;
    h->context = context;
    // The socket takes over the connection and any frames read with the handshake.
    h->curl = r->curl; r->curl = NULL;
    h->rx = r->rx; r->rx = NULL;
    h->rx_len = r->rx_len; r->rx_len = 0;
    h->rx_cap = r->rx_cap; r->rx_cap = 0;
    if (pthread_create(&h->thread, NULL, fmhttp_ws_thread, h) != 0) {
        WinHttpCloseHandle(h);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    h->thread_started = true;
    return h;
}

DWORD WinHttpWebSocketSend(HINTERNET socket, WINHTTP_WEB_SOCKET_BUFFER_TYPE type, void* buffer, DWORD size)
{
    fmhttp* h = fmhttp_cast(socket, FMHTTP_SOCKET);
    if (!h) return 6;
    unsigned flags;
    switch (type) {
    // bit 0: text, bit 1: more fragments follow
    case WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE: flags = 0; break;
    case WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE: flags = 2; break;
    case WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE: flags = 1; break;
    case WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE: flags = 3; break;
    default: return ERROR_INVALID_PARAMETER;
    }
    pthread_mutex_lock(&h->lock);
    DWORD result = ERROR_SUCCESS;
    if (h->send_pending || h->shutdown_pending) {
        result = ERROR_WINHTTP_INCORRECT_HANDLE_STATE;
    } else {
        h->send_buffer = buffer;
        h->send_size = size;
        h->send_flags = flags;
        h->send_pending = true;
    }
    pthread_mutex_unlock(&h->lock);
    return result;
}

DWORD WinHttpWebSocketReceive(HINTERNET socket, void* buffer, DWORD size, DWORD* read, WINHTTP_WEB_SOCKET_BUFFER_TYPE* type)
{
    (void) read; (void) type;  // async handles report these through READ_COMPLETE
    fmhttp* h = fmhttp_cast(socket, FMHTTP_SOCKET);
    if (!h) return 6;
    if (!buffer || !size) return ERROR_INVALID_PARAMETER;
    pthread_mutex_lock(&h->lock);
    DWORD result = ERROR_SUCCESS;
    if (h->recv_pending || h->close_received) {
        result = ERROR_WINHTTP_INCORRECT_HANDLE_STATE;
    } else {
        h->recv_buffer = buffer;
        h->recv_size = size;
        h->recv_pending = true;
    }
    pthread_mutex_unlock(&h->lock);
    return result;
}

DWORD WinHttpWebSocketShutdown(HINTERNET socket, unsigned short status, void* reason, DWORD reason_length)
{
    fmhttp* h = fmhttp_cast(socket, FMHTTP_SOCKET);
    if (!h) return 6;
    if (reason_length > 123) return ERROR_INVALID_PARAMETER;
    pthread_mutex_lock(&h->lock);
    DWORD result = ERROR_SUCCESS;
    if (h->shutdown_pending) {
        result = ERROR_WINHTTP_INCORRECT_HANDLE_STATE;
    } else {
        h->shutdown_payload[0] = (unsigned char) (status >> 8);
        h->shutdown_payload[1] = (unsigned char) status;
        if (reason_length) memcpy(h->shutdown_payload + 2, reason, reason_length);
        h->shutdown_len = 2 + reason_length;
        h->shutdown_pending = true;
    }
    pthread_mutex_unlock(&h->lock);
    return result;
}

DWORD WinHttpWebSocketQueryCloseStatus(HINTERNET socket, unsigned short* status, void* reason, DWORD capacity, DWORD* length)
{
    fmhttp* h = fmhttp_cast(socket, FMHTTP_SOCKET);
    if (!h) return 6;
    pthread_mutex_lock(&h->lock);
    DWORD result = ERROR_SUCCESS;
    if (!h->close_received) {
        result = ERROR_INVALID_PARAMETER;
    } else if (capacity < h->close_reason_len) {
        result = ERROR_INSUFFICIENT_BUFFER;
    } else {
        if (status) *status = h->close_status;
        if (reason && h->close_reason_len) memcpy(reason, h->close_reason, h->close_reason_len);
        if (length) *length = (DWORD) h->close_reason_len;
    }
    pthread_mutex_unlock(&h->lock);
    return result;
}

// ---- closing -------------------------------------------------------------------

BOOL WinHttpCloseHandle(HINTERNET handle)
{
    fmhttp* h = fmhttp_cast(handle, 0);
    if (!h) return FALSE;
    if (h->thread_started) {
        pthread_mutex_lock(&h->lock);
        h->stop = true;
        pthread_mutex_unlock(&h->lock);
        pthread_join(h->thread, NULL);
    }
    // HANDLE_CLOSING is the last callback; callers wait for it before freeing
    // the buffers and events they handed to pending operations.
    fmhttp_notify(h, WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING, &handle, sizeof(handle));
    if (h->curl) curl_easy_cleanup(h->curl);
    curl_slist_free_all(h->headers);
    if (h->body) { SecureZeroMemory(h->body, h->body_len); free(h->body); }
    free(h->response);
    free(h->rx);
    free(h->path);
    pthread_mutex_destroy(&h->lock);
    free(h);
    return TRUE;
}
