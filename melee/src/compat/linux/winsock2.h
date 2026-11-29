// Winsock subset mapped to BSD sockets.
#ifndef FREAK_MELEE_LINUX_WINSOCK2_H
#define FREAK_MELEE_LINUX_WINSOCK2_H
#include <windows.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

typedef int SOCKET;
typedef unsigned long u_long;
typedef unsigned short u_short;
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
#define WSAEWOULDBLOCK EWOULDBLOCK
#define WSAENOBUFS ENOBUFS
#define WSAECONNRESET ECONNRESET
#define SIO_UDP_CONNRESET 0
#define IOC_VENDOR 0
typedef struct { WORD wVersion, wHighVersion; } WSADATA;
static inline int WSAStartup(WORD v, WSADATA* d) { (void) v; (void) d; return 0; }
static inline int WSACleanup(void) { return 0; }
static inline int WSAGetLastError(void) { return errno; }
static inline int WSAIoctl(SOCKET s, DWORD code, void* in, DWORD inlen, void* out, DWORD outlen, DWORD* ret, void* ov, void* cb)
{
    (void) s; (void) code; (void) in; (void) inlen; (void) out; (void) outlen; (void) ov; (void) cb;
    if (ret) *ret = 0;
    return 0;
}
static inline int closesocket(SOCKET s) { return close(s); }
static inline int ioctlsocket(SOCKET s, long cmd, u_long* arg)
{
    (void) cmd;  // only FIONBIO is used
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) return -1;
    flags = *arg ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
    return fcntl(s, F_SETFL, flags);
}
// Winsock passes int* for address lengths; adapt to socklen_t*.
static inline int fmwin_getsockname(SOCKET s, struct sockaddr* a, int* len)
{
    socklen_t l = (socklen_t) *len;
    int r = getsockname(s, a, &l);
    *len = (int) l;
    return r;
}
static inline int fmwin_recvfrom(SOCKET s, char* buf, int n, int flags, struct sockaddr* a, int* len)
{
    socklen_t l = len ? (socklen_t) *len : 0;
    int r = (int) recvfrom(s, buf, (size_t) n, flags, a, len ? &l : NULL);
    if (len) *len = (int) l;
    return r;
}
#define getsockname fmwin_getsockname
#define recvfrom fmwin_recvfrom
#endif
