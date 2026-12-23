#include <string>

#include "mss/library/Dlna.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::library;

TEST(dlna_builds_a_media_server_search) {
    const std::string request = buildSsdpSearchRequest();
    CHECK(request.find("M-SEARCH * HTTP/1.1") == 0);
    CHECK(request.find("239.255.255.250:1900") != std::string::npos);
    CHECK(request.find("MediaServer:1") != std::string::npos);
}

TEST(dlna_reads_an_ssdp_reply) {
    const std::string reply =
        "HTTP/1.1 200 OK\r\n"
        "CACHE-CONTROL: max-age=1800\r\n"
        "LOCATION: http://192.168.1.5:8200/rootDesc.xml\r\n"
        "ST: urn:schemas-upnp-org:device:MediaServer:1\r\n"
        "USN: uuid:abcd::urn:schemas-upnp-org:device:MediaServer:1\r\n\r\n";
    const DlnaDevice device = parseSsdpResponse(reply);
    CHECK_EQ(device.location, std::string("http://192.168.1.5:8200/rootDesc.xml"));
    CHECK(device.udn.find("uuid:abcd") == 0);
}

TEST(dlna_ignores_replies_from_other_devices) {
    const std::string reply =
        "HTTP/1.1 200 OK\r\nLOCATION: http://192.168.1.9/desc.xml\r\nST: upnp:rootdevice\r\n\r\n";
    const DlnaDevice device = parseSsdpResponse(reply);
    CHECK(device.location.empty());
}

TEST(dlna_finds_the_content_directory) {
    const std::string xml =
        "<root><device><friendlyName>Living Room TV</friendlyName><serviceList><service>"
        "<serviceType>urn:schemas-upnp-org:service:ContentDirectory:1</serviceType>"
        "<controlURL>/ctl/ContentDir</controlURL></service></serviceList></device></root>";
    DlnaDevice device;
    CHECK(parseDeviceDescription(xml, device));
    CHECK_EQ(device.friendlyName, std::string("Living Room TV"));
    CHECK_EQ(device.controlUrl, std::string("/ctl/ContentDir"));
    CHECK_EQ(device.serviceType, std::string("urn:schemas-upnp-org:service:ContentDirectory:1"));
}

TEST(dlna_reads_browse_results) {
    // The DIDL document arrives XML-escaped inside <Result>.
    const std::string xml =
        "<s:Envelope><s:Body><u:BrowseResponse><Result>"
        "&lt;DIDL-Lite&gt;"
        "&lt;container id=\"1\" parentID=\"0\"&gt;&lt;dc:title&gt;Movies&lt;/dc:title&gt;&lt;/container&gt;"
        "&lt;item id=\"2\" parentID=\"1\"&gt;&lt;dc:title&gt;A Film&lt;/dc:title&gt;"
        "&lt;res&gt;http://192.168.1.5:8200/media/film.mp4&lt;/res&gt;&lt;/item&gt;"
        "&lt;/DIDL-Lite&gt;"
        "</Result></u:BrowseResponse></s:Body></s:Envelope>";
    const auto items = parseBrowseResponse(xml, "http://192.168.1.5:8200");
    CHECK_EQ(items.size(), static_cast<size_t>(2));
    CHECK(items[0].container);
    CHECK_EQ(items[0].title, std::string("Movies"));
    CHECK(!items[1].container);
    CHECK_EQ(items[1].title, std::string("A Film"));
    CHECK_EQ(items[1].url, std::string("http://192.168.1.5:8200/media/film.mp4"));
}
