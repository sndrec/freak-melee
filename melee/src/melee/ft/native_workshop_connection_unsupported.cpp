// The external authoring connection is a Windows named-pipe service. On other
// platforms it reports itself as unavailable.
#ifndef _WIN32
#include "native_workshop_connection.h"

namespace NativeWorkshopConnection {
bool start(Server&, Handler, void*, std::string& error)
{
    error = "The external authoring connection is not available on this platform yet.";
    return false;
}
void poll(Server&) {}
void stop(Server&) {}
void shutdown(Server&) {}
std::vector<std::string> instances() { return {}; }
bool request(const std::string&, const char*, yyjson_val*, NativeAuthoring::Reply& reply, unsigned)
{
    reply.fail("unsupported", "The external authoring connection is not available on this platform yet.");
    return false;
}
}
#endif
