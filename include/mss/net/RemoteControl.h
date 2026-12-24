#pragma once

#include <map>
#include <string>

namespace mss::net {

// The remote control server: a phone on the same network opens a page and sends
// plain requests. Parsing and routing are pure, so the PIN check and the command
// table are unit-tested without opening a socket.
struct RemoteRequest {
    std::string method;
    std::string path;
    std::map<std::string, std::string> query;
};

RemoteRequest parseRemoteRequest(const std::string& requestLine);  // "GET /cmd?pin=1234&do=pause HTTP/1.1"

enum class RemoteCommandKind { None, Page, Status, PlayPause, Play, Pause, Seek, SeekBy, Volume, Subtitle, Fullscreen };

struct RemoteCommand {
    RemoteCommandKind kind = RemoteCommandKind::None;
    double value = 0.0;
    int track = -1;
    std::string reason;   // why a command was rejected
};

RemoteCommand routeRemoteCommand(const RemoteRequest& request, const std::string& pin);

}  // namespace mss::net
