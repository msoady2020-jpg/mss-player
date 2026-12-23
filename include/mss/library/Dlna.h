#pragma once

#include <string>
#include <vector>

namespace mss::library {

// DLNA/UPnP browsing is split in two: everything that turns bytes into facts
// lives here and is unit tested, the sockets live in the app layer.
struct DlnaDevice {
    std::string friendlyName;
    std::string udn;
    std::string location;      // http://host:port/description.xml
    std::string controlUrl;    // resolved from the description document
    std::string serviceType;   // ContentDirectory service type
};

struct DlnaItem {
    std::string id;
    std::string parentId;
    std::string title;
    std::string url;           // empty for containers
    std::string mimeType;
    bool container = false;
};

// M-SEARCH datagram asking for MediaServer devices.
std::string buildSsdpSearchRequest();

// Reads the headers of an SSDP reply (the payload of one UDP datagram).
// Returns an empty device when the reply is not a MediaServer.
DlnaDevice parseSsdpResponse(const std::string& payload);

// Finds the ContentDirectory control URL inside a UPnP device description.
bool parseDeviceDescription(const std::string& xml, DlnaDevice& device);

// SOAP body for one ContentDirectory Browse call.
std::string buildBrowseRequest(const std::string& serviceType, const std::string& objectId, int start, int count);

// DIDL-Lite items of a Browse response. Relative URLs are resolved against base.
std::vector<DlnaItem> parseBrowseResponse(const std::string& xml, const std::string& baseUrl);

}  // namespace mss::library
