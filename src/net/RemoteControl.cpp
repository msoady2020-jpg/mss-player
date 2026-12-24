#include "mss/net/RemoteControl.h"

#include <cstdlib>

namespace mss::net {
namespace {

std::string urlDecode(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size()) {
            const std::string hex = text.substr(i + 1, 2);
            out.push_back(static_cast<char>(std::strtol(hex.c_str(), nullptr, 16)));
            i += 2;
        } else if (text[i] == '+') {
            out.push_back(' ');
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

}  // namespace

RemoteRequest parseRemoteRequest(const std::string& requestLine) {
    RemoteRequest request;
    size_t cursor = 0;
    auto nextToken = [&]() {
        while (cursor < requestLine.size() && requestLine[cursor] == ' ') ++cursor;
        const size_t start = cursor;
        while (cursor < requestLine.size() && requestLine[cursor] != ' ') ++cursor;
        return requestLine.substr(start, cursor - start);
    };
    request.method = nextToken();
    const std::string target = nextToken();
    const auto question = target.find('?');
    if (question == std::string::npos) {
        request.path = target;
        return request;
    }
    request.path = target.substr(0, question);
    const std::string query = target.substr(question + 1);
    size_t start = 0;
    while (start <= query.size() && !query.empty()) {
        const auto amp = query.find('&', start);
        const std::string pair = query.substr(start, amp == std::string::npos ? std::string::npos : amp - start);
        if (!pair.empty()) {
            const auto equals = pair.find('=');
            if (equals == std::string::npos) {
                request.query[urlDecode(pair)] = "";
            } else {
                request.query[urlDecode(pair.substr(0, equals))] = urlDecode(pair.substr(equals + 1));
            }
        }
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    return request;
}

RemoteCommand routeRemoteCommand(const RemoteRequest& request, const std::string& pin) {
    RemoteCommand command;
    if (request.path == "/" || request.path == "/index.html") {
        command.kind = RemoteCommandKind::Page;
        return command;
    }
    const auto pinIt = request.query.find("pin");
    if (pin.empty() || pinIt == request.query.end() || pinIt->second != pin) {
        command.reason = "wrong pin";
        return command;
    }
    if (request.path == "/status") {
        command.kind = RemoteCommandKind::Status;
        return command;
    }
    if (request.path != "/cmd") {
        command.reason = "unknown path";
        return command;
    }
    const auto actionIt = request.query.find("do");
    if (actionIt == request.query.end()) {
        command.reason = "missing action";
        return command;
    }
    const std::string& action = actionIt->second;
    auto numberAt = [&](const char* key, double fallback) {
        const auto it = request.query.find(key);
        if (it == request.query.end()) return fallback;
        return std::atof(it->second.c_str());
    };
    if (action == "playpause") command.kind = RemoteCommandKind::PlayPause;
    else if (action == "play") command.kind = RemoteCommandKind::Play;
    else if (action == "pause") command.kind = RemoteCommandKind::Pause;
    else if (action == "seek") { command.kind = RemoteCommandKind::Seek; command.value = numberAt("value", 0.0); }
    else if (action == "seekby") { command.kind = RemoteCommandKind::SeekBy; command.value = numberAt("value", 0.0); }
    else if (action == "volume") { command.kind = RemoteCommandKind::Volume; command.value = numberAt("value", 1.0); }
    else if (action == "subtitle") { command.kind = RemoteCommandKind::Subtitle; command.track = static_cast<int>(numberAt("value", -1)); }
    else if (action == "fullscreen") command.kind = RemoteCommandKind::Fullscreen;
    else command.reason = "unknown action";
    return command;
}

}  // namespace mss::net
