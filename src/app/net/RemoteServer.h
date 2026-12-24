#pragma once

#include <QObject>
#include <QString>
#include <QTcpServer>

#include <memory>

class QTcpSocket;

namespace mss::app {

// A small HTTP server for a phone on the same network: no internet, one PIN, and
// only the commands the player already has. Off until the user turns it on.
class RemoteServer : public QObject {
    Q_OBJECT
public:
    explicit RemoteServer(QObject* parent = nullptr);
    ~RemoteServer() override;

    bool start(quint16 port, QString& error);
    void stop();
    [[nodiscard]] bool running() const { return server_.isListening(); }
    [[nodiscard]] quint16 port() const { return server_.serverPort(); }
    [[nodiscard]] QString address() const;
    [[nodiscard]] QString url() const;
    [[nodiscard]] QString pin() const { return pin_; }
    void regeneratePin();

    // What the phone page shows in its status line.
    void setState(const QString& title, bool playing, double positionSec, double durationSec, double volume);

signals:
    void command(int kind, double value, int track);
    void fullscreenRequested();

private:
    void handleConnection();
    void respond(QTcpSocket* socket, const QString& status, const QString& contentType, const QString& body);
    [[nodiscard]] QString pageHtml() const;
    [[nodiscard]] QString statusJson() const;

    QTcpServer server_;
    QString pin_;
    QString title_;
    bool playing_ = false;
    double position_ = 0.0;
    double duration_ = 0.0;
    double volume_ = 1.0;
};

}  // namespace mss::app
