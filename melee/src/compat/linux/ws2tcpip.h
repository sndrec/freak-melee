#ifndef FREAK_MELEE_LINUX_WS2TCPIP_H
#define FREAK_MELEE_LINUX_WS2TCPIP_H
#include <winsock2.h>
static inline int InetPtonA(int family, const char* text, void* out) { return inet_pton(family, text, out); }
#endif
