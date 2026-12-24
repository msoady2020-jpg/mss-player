#include "net/RemoteServer.h"

#include <QHostAddress>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QTcpSocket>

#include "Diagnostics.h"
#include "mss/core/Log.h"
#include "mss/net/RemoteControl.h"

namespace mss::app {

RemoteServer::RemoteServer(QObject* parent) : QObject(parent) {
    regeneratePin();
    connect(&server_, &QTcpServer::newConnection, this, &RemoteServer::handleConnection);
}

RemoteServer::~RemoteServer() { stop(); }

void RemoteServer::regeneratePin() {
    pin_ = QStringLiteral("%1").arg(QRandomGenerator::global()->bounded(1000, 9999));
}

QString RemoteServer::address() const {
    for (const auto& address : QNetworkInterface::allAddresses()) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback()) {
            return address.toString();
        }
    }
    return QStringLiteral("127.0.0.1");
}

QString RemoteServer::url() const {
    return QStringLiteral("http://%1:%2/?pin=%3").arg(address()).arg(server_.serverPort()).arg(pin_);
}

bool RemoteServer::start(quint16 port, QString& error) {
    if (server_.isListening()) return true;
    if (!server_.listen(QHostAddress::Any, port)) {
        error = server_.errorString();
        return false;
    }
    mss::diag::note("remote: listening on " + url().toStdString());
    return true;
}

void RemoteServer::stop() {
    if (server_.isListening()) {
        server_.close();
        mss::diag::note("remote: stopped");
    }
}

void RemoteServer::setState(const QString& title, bool playing, double positionSec, double durationSec,
                            double volume) {
    title_ = title;
    playing_ = playing;
    position_ = positionSec;
    duration_ = durationSec;
    volume_ = volume;
}

void RemoteServer::respond(QTcpSocket* socket, const QString& status, const QString& contentType,
                           const QString& body) {
    const QByteArray payload = body.toUtf8();
    QString header = QStringLiteral("HTTP/1.1 %1\r\nContent-Type: %2; charset=utf-8\r\nContent-Length: %3\r\n"
                                    "Cache-Control: no-store\r\nConnection: close\r\n\r\n")
                         .arg(status, contentType)
                         .arg(payload.size());
    socket->write(header.toUtf8());
    socket->write(payload);
    socket->disconnectFromHost();
}

void RemoteServer::handleConnection() {
    while (QTcpSocket* socket = server_.nextPendingConnection()) {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            if (socket->property("handled").toBool()) return;
            const QByteArray line = socket->readLine(2048);
            if (line.isEmpty()) return;
            socket->setProperty("handled", true);
            const auto request = mss::net::parseRemoteRequest(line.toStdString());
            const auto routed = mss::net::routeRemoteCommand(request, pin_.toStdString());
            switch (routed.kind) {
                case mss::net::RemoteCommandKind::Page:
                    respond(socket, QStringLiteral("200 OK"), QStringLiteral("text/html"), pageHtml());
                    return;
                case mss::net::RemoteCommandKind::Status:
                    respond(socket, QStringLiteral("200 OK"), QStringLiteral("application/json"), statusJson());
                    return;
                case mss::net::RemoteCommandKind::None:
                    respond(socket, QStringLiteral("403 Forbidden"), QStringLiteral("text/plain"),
                            QString::fromStdString(routed.reason));
                    return;
                case mss::net::RemoteCommandKind::Fullscreen:
                    emit fullscreenRequested();
                    break;
                default:
                    emit command(static_cast<int>(routed.kind), routed.value, routed.track);
                    break;
            }
            respond(socket, QStringLiteral("200 OK"), QStringLiteral("application/json"), statusJson());
        });
    }
}

QString RemoteServer::statusJson() const {
    return QStringLiteral("{\"title\":\"%1\",\"playing\":%2,\"position\":%3,\"duration\":%4,\"volume\":%5}")
        .arg(title_, playing_ ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(position_)
        .arg(duration_)
        .arg(volume_);
}

QString RemoteServer::pageHtml() const {
    return QStringLiteral(R"MSSPAGE(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>MSS Player</title>
<style>
body{background:#0b0b0c;color:#eee;font-family:system-ui,sans-serif;margin:0;padding:18px}
h1{font-size:15px;letter-spacing:2px;color:#e0a33e;font-weight:600;margin:0 0 14px}
.card{background:#141416;border:1px solid #26262a;padding:14px;margin-bottom:14px}
.title{font-size:14px;margin-bottom:6px}
.meta{font:12px monospace;color:#8a8a92}
button{background:#1c1c20;color:#eee;border:1px solid #333;padding:14px;font-size:15px;width:100%}
button:active{background:#e0a33e;color:#000}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
input[type=range]{width:100%}
</style></head><body>
<h1>MSS PLAYER · REMOTE</h1>
<div class="card"><div class="title" id="title">—</div><div class="meta" id="meta"></div></div>
<div class="grid" style="margin-bottom:14px">
<button onclick="cmd('playpause')">Play / Pause</button>
<button onclick="cmd('fullscreen')">Fullscreen</button>
<button onclick="cmd('seekby',-10)">-10s</button>
<button onclick="cmd('seekby',10)">+10s</button>
<button onclick="cmd('seekby',-60)">-1m</button>
<button onclick="cmd('seekby',60)">+1m</button>
<button onclick="cmd('subtitle')">Subtitles</button>
<button onclick="cmd('pause')">Pause</button>
</div>
<div class="card">Volume<input type="range" min="0" max="150" value="100" id="vol" oninput="setVol(this.value)"></div>
<script>
const pin=new URLSearchParams(location.search).get('pin')||'';
function cmd(do_,value){fetch('/cmd?pin='+pin+'&do='+do_+(value!==undefined?('&value='+value):'')).then(refresh)}
function setVol(v){fetch('/cmd?pin='+pin+'&do=volume&value='+(v/100))}
function refresh(){fetch('/status?pin='+pin).then(r=>r.json()).then(s=>{
document.getElementById('title').textContent=s.title||'—';
const t=x=>{x=Math.max(0,Math.floor(x));return Math.floor(x/60)+':'+String(x%60).padStart(2,'0')};
document.getElementById('meta').textContent=(s.playing?'playing':'paused')+' · '+t(s.position)+' / '+t(s.duration)})}
refresh();setInterval(refresh,3000);
</script></body></html>)MSSPAGE");
}

}  // namespace mss::app
