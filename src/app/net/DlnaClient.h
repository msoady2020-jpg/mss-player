#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

#include <functional>
#include <vector>

#include "mss/library/Dlna.h"

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
class QUdpSocket;

namespace mss::app {

// Finds DLNA media servers on the local network and browses their
// ContentDirectory. Everything it parses comes from mss::library (unit tested);
// this class only moves bytes.
class DlnaClient : public QObject {
    Q_OBJECT
public:
    explicit DlnaClient(QObject* parent = nullptr);

    using DeviceHandler = std::function<void(const std::vector<library::DlnaDevice>&)>;
    using ItemHandler = std::function<void(const std::vector<library::DlnaItem>&)>;
    using ErrorHandler = std::function<void(const QString&)>;

    void discover(DeviceHandler onDevices, ErrorHandler onError, int timeoutMs = 2500);
    void browse(const library::DlnaDevice& device, const std::string& objectId, ItemHandler onItems,
                ErrorHandler onError);

private:
    void resolveDevice(const library::DlnaDevice& device);
    void finishDiscovery();

    QNetworkAccessManager* network_ = nullptr;
    QUdpSocket* socket_ = nullptr;
    QTimer* timer_ = nullptr;
    std::vector<library::DlnaDevice> found_;
    DeviceHandler deviceHandler_;
    ErrorHandler errorHandler_;
    int pendingDescriptions_ = 0;
};

}  // namespace mss::app
