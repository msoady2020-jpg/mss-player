#include "ui/Icons.h"

#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace mss::ui {
namespace {

QSvgRenderer* renderer(const QString& name) {
    static QHash<QString, QSvgRenderer*> cache;
    const auto it = cache.find(name);
    if (it != cache.end()) return it.value();
    auto* render = new QSvgRenderer(QStringLiteral(":/icons/%1.svg").arg(name));
    cache.insert(name, render);
    return render;
}

QPixmap tinted(const QString& name, int size, const QColor& color, qreal dpr) {
    if (size <= 0) size = 16;
    const qreal ratio = dpr > 0.0 ? dpr : 1.0;
    QPixmap pixmap(QSize(size, size) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QSvgRenderer* svg = renderer(name);
    if (!svg->isValid()) return pixmap;

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    svg->render(&painter, QRectF(0, 0, size, size));
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(QRectF(0, 0, size, size), color);
    return pixmap;
}

}  // namespace

bool Icon::exists(const QString& name) { return renderer(name)->isValid(); }

QPixmap Icon::pixmap(const QString& name, int size, const QColor& color, qreal dpr) {
    return tinted(name, size, color, dpr);
}

QIcon Icon::icon(const QString& name, int size, const QColor& color) {
    QIcon result;
    result.addPixmap(tinted(name, size, color, 1.0));
    result.addPixmap(tinted(name, size, color, 2.0), QIcon::Normal, QIcon::On);
    return result;
}

void Icon::paint(QPainter& painter, const QString& name, const QRectF& rect, const QColor& color) {
    QSvgRenderer* svg = renderer(name);
    if (!svg->isValid()) return;
    painter.save();
    svg->render(&painter, rect);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(rect, color);
    painter.restore();
}

void Icon::paintMark(QPainter& painter, const QRectF& rect, const QColor& color) {
    paint(painter, QStringLiteral("mark"), rect, color);
}

}  // namespace mss::ui
