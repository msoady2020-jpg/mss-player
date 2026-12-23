#include "net/DlnaClient.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUdpSocket>

#include <algorithm>

#include "mss/core/Log.h"

namespace mss::app {
namespace {

constexpr const char* kSsdpAddress = "239.255.255.250";
constexpr quint16 kSsdpPort = 1900;

QUrl absoluteUrl(const QUrl& base, const QString& reference) {
    if (reference.isEmpty()) return {};
    const QUrl direct(reference);
    if (direct.isValid() && !direct.scheme().isEmpty()) return direct;
    return base.resolved(QUrl(reference));
}

}  // namespace

DlnaClient::DlnaClient(QObject* parent) : QObject(parent) {
    network_ = new QNetworkAccessManager(this);
}

void DlnaClient::discover(DeviceHandler onDevices, ErrorHandler onError, int timeoutMs) {
    deviceHandler_ = std::move(onDevices);
    errorHandler_ = std::move(onError);
    found_.clear();

    if (socket_) socket_->deleteLater();
    socket_ = new QUdpSocket(this);
    if (!socket_->bind(QHostAddress::AnyIPv4, 0, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        if (errorHandler_) errorHandler_(QStringLiteral("cannot open the discovery socket"));
        return;
    }

    connect(socket_, &QUdpSocket::readyRead, this, [this] {
        while (socket_ && socket_->hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(static_cast<int>(socket_->pendingDatagramSize()));
            socket_->readDatagram(datagram.data(), datagram.size());
            const library::DlnaDevice device = library::parseSsdpResponse(datagram.toStdString());
            if (device.location.empty()) continue;
            const bool known = std::any_of(found_.begin(), found_.end(),
                                           [&device](const library::DlnaDevice& existing) {
                                               return existing.location == device.location;
                                           });
            if (!known) found_.push_back(device);
        }
    });

    const QByteArray request = QByteArray::fromStdString(library::buildSsdpSearchRequest());
    socket_->writeDatagram(request, QHostAddress(QString::fromLatin1(kSsdpAddress)), kSsdpPort);

    if (timer_) timer_->deleteLater();
    timer_ = new QTimer(this);
    timer_->setSingleShot(true);
    connect(timer_, &QTimer::timeout, this, [this] { finishDiscovery(); });
    timer_->start(timeoutMs);
}

void DlnaClient::finishDiscovery() {
    if (socket_) {
        socket_->close();
        socket_->deleteLater();
        socket_ = nullptr;
    }
    if (found_.empty()) {
        if (errorHandler_) errorHandler_(QStringLiteral("no media server answered"));
        return;
    }
    // The SSDP reply only carries the description URL; the friendly name and the
    // control URL come from the device description.
    pendingDescriptions_ = static_cast<int>(found_.size());
    for (const auto& device : found_) resolveDevice(device);
}

void DlnaClient::resolveDevice(const library::DlnaDevice& device) {
    QNetworkRequest request(QUrl(QString::fromStdString(device.location)));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, device] {
        reply->deleteLater();
        library::DlnaDevice resolved = device;
        if (reply->error() == QNetworkReply::NoError) {
            const std::string xml = reply->readAll().toStdString();
            library::parseDeviceDescription(xml, resolved);
        }
        const bool usable = !resolved.controlUrl.empty();
        if (usable) {
            const QUrl base(QString::fromStdString(resolved.location));
            const QUrl control = absoluteUrl(base, QString::fromStdString(resolved.controlUrl));
            resolved.controlUrl = control.toString().toStdString();
            // Replace the placeholder that was queued by the SSDP reply.
            for (auto& entry : found_) {
                if (entry.location == device.location) {
                    entry = resolved;
                    break;
                }
            }
        }
        if (--pendingDescriptions_ <= 0) {
            found_.erase(std::remove_if(found_.begin(), found_.end(),
                                        [](const library::DlnaDevice& entry) { return entry.controlUrl.empty(); }),
                         found_.end());
            if (deviceHandler_) deviceHandler_(found_);
        }
    });
}

void DlnaClient::browse(const library::DlnaDevice& device, const std::string& objectId, ItemHandler onItems,
                        ErrorHandler onError) {
    if (device.controlUrl.empty()) {
        if (onError) onError(QStringLiteral("this device does not expose a ContentDirectory"));
        return;
    }
    const std::string service = device.serviceType.empty() ? "urn:schemas-upnp-org:service:ContentDirectory:1"
                                                           : device.serviceType;
    const std::string body = library::buildBrowseRequest(service, objectId, 0, 200);

    QNetworkRequest request(QUrl(QString::fromStdString(device.controlUrl)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/xml; charset=\"utf-8\""));
    request.setRawHeader("SOAPACTION", QStringLiteral("\"%1#Browse\"").arg(QString::fromStdString(service)).toUtf8());

    QNetworkReply* reply = network_->post(request, QByteArray::fromStdString(body));
    connect(reply, &QNetworkReply::finished, this, [this, reply, device, onItems, onError] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            logWarn("dlna", "browse failed: " + reply->errorString().toStdString());
            if (onError) onError(reply->errorString());
            return;
        }
        const std::string xml = reply->readAll().toStdString();
        const std::string base = device.controlUrl;
        auto items = library::parseBrowseResponse(xml, base);
        if (onItems) onItems(items);
    });
}

}  // namespace mss::app
