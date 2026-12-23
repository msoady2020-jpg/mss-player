#include "mss/library/Dlna.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "mss/core/Str.h"

namespace mss::library {
namespace {

std::string lowerCopy(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

// Header value by name, case-insensitive, from a CRLF header block.
std::string headerValue(const std::string& block, const std::string& name) {
    const std::string needle = lowerCopy(name) + ":";
    std::istringstream stream(block);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string lower = lowerCopy(line);
        if (lower.rfind(needle, 0) != 0) continue;
        return str::trim(line.substr(needle.size()));
    }
    return {};
}

std::string xmlUnescape(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '&') {
            out.push_back(text[i]);
            continue;
        }
        const size_t end = text.find(';', i);
        if (end == std::string::npos) {
            out.push_back(text[i]);
            continue;
        }
        const std::string entity = text.substr(i + 1, end - i - 1);
        if (entity == "amp") out.push_back('&');
        else if (entity == "lt") out.push_back('<');
        else if (entity == "gt") out.push_back('>');
        else if (entity == "quot") out.push_back('"');
        else if (entity == "apos") out.push_back('\'');
        else if (!entity.empty() && entity[0] == '#') {
            const int code = std::atoi(entity.c_str() + 1);
            if (code > 0 && code < 128) out.push_back(static_cast<char>(code));
        }
        i = end;
    }
    return out;
}

// Value of the first <tag>...</tag> (namespace prefix ignored).
std::string tagValue(const std::string& xml, const std::string& tag, size_t from = 0, size_t* endOut = nullptr) {
    const std::string open = "<" + tag;
    size_t start = xml.find(open, from);
    while (start != std::string::npos) {
        const size_t after = start + open.size();
        if (after < xml.size() && (xml[after] == '>' || xml[after] == ' ' || xml[after] == '/')) break;
        start = xml.find(open, after);
    }
    if (start == std::string::npos) return {};
    const size_t openEnd = xml.find('>', start);
    if (openEnd == std::string::npos) return {};
    if (xml[openEnd - 1] == '/') {
        if (endOut) *endOut = openEnd + 1;
        return {};
    }
    const std::string close = "</" + tag + ">";
    const size_t closeStart = xml.find(close, openEnd);
    if (closeStart == std::string::npos) return {};
    if (endOut) *endOut = closeStart + close.size();
    return xmlUnescape(xml.substr(openEnd + 1, closeStart - openEnd - 1));
}

std::string attributeValue(const std::string& tagText, const std::string& name) {
    const std::string needle = " " + name + "=\"";
    size_t at = tagText.find(needle);
    if (at == std::string::npos) {
        const std::string alt = " " + name + "='";
        at = tagText.find(alt);
        if (at == std::string::npos) return {};
        const size_t start = at + alt.size();
        const size_t end = tagText.find('\'', start);
        return end == std::string::npos ? std::string() : tagText.substr(start, end - start);
    }
    const size_t start = at + needle.size();
    const size_t end = tagText.find('"', start);
    return end == std::string::npos ? std::string() : tagText.substr(start, end - start);
}

}  // namespace

std::string buildSsdpSearchRequest() {
    return "M-SEARCH * HTTP/1.1\r\n"
           "HOST: 239.255.255.250:1900\r\n"
           "MAN: \"ssdp:discover\"\r\n"
           "MX: 2\r\n"
           "ST: urn:schemas-upnp-org:device:MediaServer:1\r\n"
           "\r\n";
}

DlnaDevice parseSsdpResponse(const std::string& payload) {
    DlnaDevice device;
    const std::string st = headerValue(payload, "ST");
    const std::string usn = headerValue(payload, "USN");
    if (lowerCopy(st).find("mediaserver") == std::string::npos &&
        lowerCopy(usn).find("mediaserver") == std::string::npos) {
        return device;
    }
    device.location = headerValue(payload, "LOCATION");
    device.udn = usn;
    device.friendlyName = usn.empty() ? device.location : usn;
    return device;
}

bool parseDeviceDescription(const std::string& xml, DlnaDevice& device) {
    const std::string name = tagValue(xml, "friendlyName");
    if (!name.empty()) device.friendlyName = name;

    // Find the ContentDirectory service block and take its controlURL.
    size_t at = xml.find("ContentDirectory");
    while (at != std::string::npos) {
        size_t end = 0;
        const std::string control = tagValue(xml, "controlURL", at, &end);
        if (!control.empty()) {
            const std::string type = tagValue(xml, "serviceType", at);
            device.serviceType = type.empty() ? "urn:schemas-upnp-org:service:ContentDirectory:1" : type;
            device.controlUrl = control;
            return true;
        }
        at = xml.find("ContentDirectory", at + 1);
    }
    return false;
}

std::string buildBrowseRequest(const std::string& serviceType, const std::string& objectId, int start, int count) {
    std::ostringstream body;
    body << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
         << "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
            "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
         << "<u:Browse xmlns:u=\"" << serviceType << "\">"
         << "<ObjectID>" << objectId << "</ObjectID>"
         << "<BrowseFlag>BrowseDirectChildren</BrowseFlag>"
         << "<Filter>*</Filter>"
         << "<StartingIndex>" << start << "</StartingIndex>"
         << "<RequestedCount>" << count << "</RequestedCount>"
         << "<SortCriteria></SortCriteria>"
         << "</u:Browse></s:Body></s:Envelope>";
    return body.str();
}

std::vector<DlnaItem> parseBrowseResponse(const std::string& xml, const std::string& baseUrl) {
    std::vector<DlnaItem> items;
    // The DIDL document is escaped inside <Result>, so it arrives as text.
    const std::string didl = tagValue(xml, "Result").empty() ? xml : tagValue(xml, "Result");

    size_t at = 0;
    while (true) {
        size_t open = didl.find("<item", at);
        size_t container = didl.find("<container", at);
        if (open == std::string::npos && container == std::string::npos) break;
        const bool isContainer = container != std::string::npos && (open == std::string::npos || container < open);
        const size_t start = isContainer ? container : open;
        const size_t tagEnd = didl.find('>', start);
        if (tagEnd == std::string::npos) break;
        const std::string tagText = didl.substr(start, tagEnd - start);
        const std::string closeTag = isContainer ? "</container>" : "</item>";
        const size_t close = didl.find(closeTag, tagEnd);
        if (close == std::string::npos) break;
        const std::string body = didl.substr(tagEnd + 1, close - tagEnd - 1);

        DlnaItem item;
        item.container = isContainer;
        item.id = attributeValue(tagText, "id");
        item.parentId = attributeValue(tagText, "parentID");
        item.title = tagValue(body, "dc:title");
        if (item.title.empty()) item.title = tagValue(body, "title");
        item.mimeType = tagValue(body, "upnp:class").empty() ? std::string() : tagValue(body, "upnp:class");
        std::string res = tagValue(body, "res");
        if (res.empty()) res = tagValue(body, "res");
        if (res.rfind("http://", 0) != 0 && res.rfind("https://", 0) != 0 && !res.empty() && !baseUrl.empty()) {
            res = baseUrl + (res.rfind('/', 0) == 0 ? "" : "/") + res;
        }
        item.url = res;
        items.push_back(item);
        at = close + closeTag.size();
    }
    return items;
}

}  // namespace mss::library
