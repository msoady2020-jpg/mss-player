#include "ui/Widgets.h"

#include <QEnterEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QSlider>
#include <QStringList>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <memory>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>

#include "Application.h"
#include "mss/core/Fs.h"
#include "ui/Icons.h"
#include "ui/Theme.h"

namespace mss::ui {


QString mediaDialogFilter() {
    QStringList patterns;
    for (const auto& ext : mss::fs::videoExtensionList()) {
        patterns << QStringLiteral("*.") + QString::fromStdString(ext);
    }
    for (const auto& ext : mss::fs::audioExtensionList()) {
        patterns << QStringLiteral("*.") + QString::fromStdString(ext);
    }
    return QStringLiteral("Media (%1);;All files (*.*)").arg(patterns.join(QLatin1Char(' ')));
}

QFileDialog* makeMediaDialog(QWidget* parent, const QString& caption) {
    auto& settings = mss::app::Application::instance().settings();
    QString start = QString::fromStdString(settings.lastMediaDir);
    if (start.isEmpty() || !QFileInfo(start).isDir()) start = QDir::homePath();

    auto* dialog = new QFileDialog(parent, caption, start, mediaDialogFilter());
    dialog->setFileMode(QFileDialog::ExistingFile);
    dialog->setAcceptMode(QFileDialog::AcceptOpen);
    return dialog;
}

QString pickMediaFile(QWidget* parent, const QString& caption) {
    auto& settings = mss::app::Application::instance().settings();
    std::unique_ptr<QFileDialog> dialog(makeMediaDialog(parent, caption));
    if (dialog->exec() != QDialog::Accepted) return {};
    const QStringList chosen = dialog->selectedFiles();
    if (chosen.isEmpty()) return {};

    const QString file = chosen.first();
    const QString folder = QFileInfo(file).absolutePath();
    if (!folder.isEmpty()) {
        settings.lastMediaDir = folder.toStdString();
        mss::app::Application::instance().saveSettings();
    }
    return file;
}

namespace {

Theme& theme() { return Theme::instance(); }

}  // namespace

// --------------------------------------------------------------------- Label
Label::Label(const QString& text, QWidget* parent) : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    label_ = new QLabel(text, this);
    label_->setObjectName(QStringLiteral("MonoLabel"));
    label_->setFont(theme().monoFont(9));
    layout->addWidget(label_);
    layout->addStretch(1);
}

void Label::setText(const QString& text) { label_->setText(text); }

void Label::setRole(const QString& role) {
    if (role == QLatin1String("mono")) {
        label_->setObjectName(QStringLiteral("MonoLabel"));
        label_->setFont(theme().monoFont(9));
    } else if (role == QLatin1String("muted")) {
        label_->setObjectName(QStringLiteral("Muted"));
        label_->setFont(theme().uiFont(12));
    } else if (role == QLatin1String("dim")) {
        label_->setObjectName(QStringLiteral("Dim"));
        label_->setFont(theme().uiFont(11));
    } else if (role == QLatin1String("amber")) {
        label_->setObjectName(QStringLiteral("Amber"));
        label_->setFont(theme().monoFont(9));
    } else if (role == QLatin1String("danger")) {
        label_->setObjectName(QStringLiteral("Danger"));
        label_->setFont(theme().uiFont(12));
    }
    label_->style()->unpolish(label_);
    label_->style()->polish(label_);
}

// ----------------------------------------------------------------------- Btn
Btn::Btn(const QString& text, Kind kind, QWidget* parent) : QPushButton(text, parent), kind_(kind) {
    setCursor(Qt::PointingHandCursor);
    setFont(theme().uiFont(12));
    restyle();
}

void Btn::setKind(Kind kind) {
    kind_ = kind;
    restyle();
}

void Btn::restyle() {
    switch (kind_) {
        case Primary: setProperty("kind", "primary"); break;
        case Bare: setProperty("kind", "bare"); break;
        case Danger: setProperty("kind", "danger"); break;
        default: setProperty("kind", "default"); break;
    }
    style()->unpolish(this);
    style()->polish(this);
}

void Btn::setIconName(const QString& name, int size) {
    setIcon(Icon::icon(name, size, kind_ == Primary ? theme().colors().ink : theme().colors().txt));
    setIconSize(QSize(size, size));
}

// ------------------------------------------------------------------- IconBtn
IconBtn::IconBtn(const QString& iconName, const QString& tooltip, int size, QWidget* parent)
    : QToolButton(parent), name_(iconName), size_(size) {
    setToolTip(tooltip);
    setCursor(Qt::PointingHandCursor);
    setIconSize(QSize(size, size));
    setIcon(Icon::icon(iconName, size, theme().colors().mut));
    setFixedSize(size + 14, size + 12);
}

void IconBtn::setIconName(const QString& name) {
    name_ = name;
    setIcon(Icon::icon(name, size_, theme().colors().mut));
}

void IconBtn::setTint(const QColor& color) { setIcon(Icon::icon(name_, size_, color)); }

// ---------------------------------------------------------------------- Chip
Chip::Chip(const QString& text, QWidget* parent) : QPushButton(text, parent) {
    setCheckable(true);
    setProperty("kind", "chip");
    setCursor(Qt::PointingHandCursor);
    setFont(theme().monoFont(10));
}

// -------------------------------------------------------------------- Toggle
Toggle::Toggle(bool checked, QWidget* parent) : QPushButton(parent) {
    setCheckable(true);
    setChecked(checked);
    setFixedSize(34, 18);
    setCursor(Qt::PointingHandCursor);
    connect(this, &QPushButton::toggled, this, [this] { update(); });
}

void Toggle::setCheckedSilent(bool value) {
    const bool blocked = blockSignals(true);
    setChecked(value);
    blockSignals(blocked);
    update();
}

void Toggle::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);
    const QRectF track(0.5, 0.5, width() - 1, height() - 1);
    painter.setPen(QPen(isChecked() ? theme().colors().amber : theme().colors().line2));
    painter.setBrush(isChecked() ? QColor(224, 163, 62, 40) : QColor(Qt::transparent));
    painter.drawRect(track);
    const qreal knobX = isChecked() ? width() - 15.0 : 4.0;
    painter.fillRect(QRectF(knobX, 4, 11, height() - 8), isChecked() ? theme().colors().amber : theme().colors().mut2);
}

// ------------------------------------------------------------------ KnobRow
KnobRow::KnobRow(const QString& label, double minimum, double maximum, double value, const QString& suffix,
                 QWidget* parent)
    : QWidget(parent), minimum_(minimum), maximum_(maximum), suffix_(suffix) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 2, 0, 2);
    layout->setSpacing(8);

    toggle_ = new Toggle(true, this);
    toggle_->setToolTip(QStringLiteral("Enable this stage"));
    name_ = new QLabel(label, this);
    name_->setFont(theme().uiFont(12));
    name_->setMinimumWidth(110);
    slider_ = new QSlider(Qt::Horizontal, this);
    slider_->setRange(static_cast<int>(minimum * 10), static_cast<int>(maximum * 10));
    slider_->setValue(static_cast<int>(value * 10));
    readout_ = new QLabel(QString::number(value, 'g', 3) + suffix_, this);
    readout_->setFont(theme().monoFont(10));
    readout_->setMinimumWidth(48);
    readout_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    layout->addWidget(toggle_);
    layout->addWidget(name_);
    layout->addWidget(slider_, 1);
    layout->addWidget(readout_);

    connect(slider_, &QSlider::valueChanged, this, [this](int raw) {
        const double current = raw / 10.0;
        readout_->setText(QString::number(current, 'g', 3) + suffix_);
        emit valueChanged(current);
    });
    connect(toggle_, &QPushButton::toggled, this, [this](bool on) {
        slider_->setEnabled(on);
        readout_->setEnabled(on);
        emit toggled(on);
    });
}

double KnobRow::value() const { return slider_->value() / 10.0; }
void KnobRow::setValue(double value) { slider_->setValue(static_cast<int>(value * 10)); }
void KnobRow::setEnabledKnob(bool enabled) { toggle_->setCheckedSilent(enabled); slider_->setEnabled(enabled); }
bool KnobRow::knobEnabled() const { return toggle_->isChecked(); }

// ---------------------------------------------------------------- SectionHead
SectionHead::SectionHead(const QString& title, const QString& note, QWidget* parent) : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 10, 0, 6);
    auto* label = new QLabel(title, this);
    label->setFont(theme().monoFont(9));
    label->setStyleSheet(QStringLiteral("color:%1; letter-spacing:1.6px;").arg(Theme::hex(theme().colors().mut2)));
    layout->addWidget(label);
    if (!note.isEmpty()) {
        auto* noteLabel = new QLabel(note, this);
        noteLabel->setFont(theme().uiFont(11));
        noteLabel->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(theme().colors().mut2)));
        layout->addSpacing(10);
        layout->addWidget(noteLabel);
    }
    layout->addStretch(1);
    auto* line = new QFrame(this);
    line->setObjectName(QStringLiteral("Hairline"));
    line->setFixedHeight(1);
    layout->addWidget(line, 1);
}

// ----------------------------------------------------------------------- Card
Card::Card(QWidget* parent) : QFrame(parent) { setObjectName(QStringLiteral("Card")); }

// ----------------------------------------------------------------- PosterCard
PosterCard::PosterCard(const QString& title, const QString& subtitle, const QString& thumbPath, double progress,
                       bool favorite, QWidget* parent)
    : QWidget(parent), title_(title), subtitle_(subtitle), thumb_(thumbPath), progress_(progress), favorite_(favorite) {
    setMinimumSize(150, 150);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover, true);
}

void PosterCard::setSelected(bool selected) {
    selected_ = selected;
    update();
}

void PosterCard::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF frame(0.5, 0.5, width() - 1, height() - 1);

    QPixmap art;
    if (!thumb_.isEmpty()) art = QPixmap(thumb_);
    if (!art.isNull()) {
        painter.save();
        QPainterPath clip;
        clip.addRect(QRectF(frame.left(), frame.top(), frame.width(), frame.height() - 44));
        painter.setClipPath(clip);
        painter.drawPixmap(QRect(static_cast<int>(frame.left()), static_cast<int>(frame.top()),
                                 static_cast<int>(frame.width()), static_cast<int>(frame.height() - 44)),
                           art.scaled(static_cast<int>(frame.width()), static_cast<int>(frame.height() - 44),
                                      Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
        painter.restore();
    } else {
        painter.fillRect(QRectF(frame.left(), frame.top(), frame.width(), frame.height() - 44),
                         hovered_ ? theme().colors().raised : theme().colors().panel);
        Icon::paint(painter, QStringLiteral("film"),
                    QRectF(frame.center().x() - 14, frame.center().y() - 34, 28, 28), theme().colors().line2);
    }

    painter.setPen(QPen(hovered_ || selected_ ? theme().colors().amber : theme().colors().line));
    painter.drawRect(frame);

    if (progress_ > 0.0) {
        const qreal barWidth = frame.width() * std::min(1.0, progress_ / 100.0);
        painter.fillRect(QRectF(frame.left(), frame.bottom() - 1.5, barWidth, 2), theme().colors().amber);
    }

    const QRectF textRect(frame.left() + 8, frame.bottom() - 42, frame.width() - 16, 18);
    painter.setPen(theme().colors().txt);
    painter.setFont(theme().uiFont(12, QFont::DemiBold));
    painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                     painter.fontMetrics().elidedText(title_, Qt::ElideRight, static_cast<int>(textRect.width())));

    painter.setPen(theme().colors().mut);
    painter.setFont(theme().monoFont(9));
    painter.drawText(QRectF(textRect.left(), textRect.bottom() + 1, textRect.width(), 14),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     painter.fontMetrics().elidedText(subtitle_, Qt::ElideRight, static_cast<int>(textRect.width())));

    if (favorite_) {
        Icon::paint(painter, QStringLiteral("star"), QRectF(frame.right() - 20, frame.top() + 6, 12, 12),
                    theme().colors().amber);
    }
}

void PosterCard::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::RightButton) emit contextMenuRequested(event->globalPosition().toPoint());
}

void PosterCard::mouseDoubleClickEvent(QMouseEvent*) { emit activated(); }

void PosterCard::enterEvent(QEnterEvent*) {
    hovered_ = true;
    update();
}

void PosterCard::leaveEvent(QEvent*) {
    hovered_ = false;
    update();
}

// ------------------------------------------------------------------ ToastHost
ToastHost::ToastHost(QWidget* parent) : QWidget(parent) {
    // A toast never eats a tap. It sits over the picture, and the man watching
    // presses the picture: a strip that swallowed the press would be a control
    // that stopped working while a message was up.
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    layout_ = new QVBoxLayout(this);
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(8);
    layout_->addStretch(1);
    if (parent) parent->installEventFilter(this);
}

namespace {
// The control bar is 108 px tall at the bottom of the player page, so the stack
// sits just above it. A toast in the middle of the picture covers the film, and
// covering the film is the one thing a toast must never do.
constexpr int kToastBarGap = 120;
constexpr int kToastMaxWidth = 420;
constexpr int kToastMinWidth = 240;
}  // namespace

void ToastHost::showToast(const QString& title, const QString& body, bool warning, int timeoutMs) {
    // An empty message draws no card at all. A card with no text in it collapses
    // to a black rectangle, and three of those over a playing film look like a
    // fault in the video rather than a message.
    if (title.isEmpty() && body.isEmpty()) return;
    const QColor accent = warning ? theme().colors().danger : theme().colors().amber;

    // The same title is the same message. Zoom, night mode and the sleep timer
    // are tapped repeatedly, and each tap used to leave its own card behind.
    for (auto& item : items_) {
        if (item.title != title) continue;
        if (item.titleLabel) {
            item.titleLabel->setText(title);
            item.titleLabel->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(accent)));
        }
        if (item.bodyLabel) {
            item.bodyLabel->setText(body);
            item.bodyLabel->setVisible(!body.isEmpty());
        }
        if (item.widget) {
            item.widget->setStyleSheet(QStringLiteral("QFrame#Card { border: 1px solid %1; border-radius: 6px;"
                                                      " background: %2; }")
                                           .arg(Theme::hex(accent), Theme::hex(theme().colors().panel)));
        }
        if (item.timer) item.timer->start(timeoutMs);
        raise();
        QWidget::show();
        relayout();
        return;
    }

    auto* card = new QFrame(this);
    card->setObjectName(QStringLiteral("Card"));
    // Solid, not translucent: over a bright frame a see-through card reads as a
    // black slab with nothing written on it.
    card->setStyleSheet(QStringLiteral("QFrame#Card { border: 1px solid %1; border-radius: 6px; background: %2; }")
                            .arg(Theme::hex(accent), Theme::hex(theme().colors().panel)));
    card->setMinimumWidth(kToastMinWidth);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(14, 10, 14, 10);
    cardLayout->setSpacing(4);
    auto* titleLabel = new QLabel(title, card);
    titleLabel->setFont(theme().uiFont(12, QFont::DemiBold));
    titleLabel->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(accent)));
    titleLabel->setWordWrap(true);
    cardLayout->addWidget(titleLabel);
    auto* bodyLabel = new QLabel(body, card);
    bodyLabel->setFont(theme().monoFont(10));
    bodyLabel->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(theme().colors().mut)));
    bodyLabel->setWordWrap(true);
    bodyLabel->setVisible(!body.isEmpty());
    cardLayout->addWidget(bodyLabel);

    layout_->insertWidget(layout_->count() - 1, card, 0, Qt::AlignHCenter);
    // A hidden widget contributes nothing to its layout's size hint, so the card
    // is shown before anything measures the host: a host sized from a layout that
    // cannot see its children is zero pixels tall, and a zero-height toast is an
    // invisible toast - the app's only feedback channel, silently gone.
    card->show();
    auto* timer = new QTimer(card);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, this, [this, card] { removeItem(card); });
    timer->start(timeoutMs);
    items_.append(Item{card, titleLabel, bodyLabel, timer, title});
    raise();
    QWidget::show();
    relayout();
}

void ToastHost::removeItem(QWidget* card) {
    for (int i = 0; i < items_.size(); ++i) {
        if (items_[i].widget != card) continue;
        items_.removeAt(i);
        break;
    }
    if (card) card->deleteLater();
    relayout();
}

void ToastHost::resizeEvent(QResizeEvent*) { relayout(); }

bool ToastHost::eventFilter(QObject* watched, QEvent* event) {
    if (watched == parentWidget() && event->type() == QEvent::Resize) relayout();
    return QWidget::eventFilter(watched, event);
}

void ToastHost::relayout() {
    if (!parentWidget()) return;
    const int width = std::min(kToastMaxWidth, std::max(kToastMinWidth, parentWidget()->width() - 40));
    setFixedWidth(width);
    // A wrapped label has no height until it knows the width it wraps at, and the
    // card was measured before it had one: a two-line message arrived in a
    // one-line card and the second line was clipped - which is exactly what the
    // "file it cannot play" message looked like on the first capture. Every card
    // is now measured at the width it will actually be drawn at.
    for (auto& item : items_) {
        if (!item.widget) continue;
        item.widget->setFixedWidth(width);
        const int needed = item.widget->heightForWidth(width);
        if (needed > 0) item.widget->setFixedHeight(needed);
    }
    // The host is a strip at the bottom, above the bar, and it grows upward with
    // the cards in it: the newest card is the one nearest the bar.
    int wanted = layout_->sizeHint().height();
    if (wanted <= 0) {
        // Belt and braces: measure the cards themselves if the layout has not
        // caught up yet.
        wanted = 0;
        for (const auto& item : items_) {
            if (item.widget && item.widget->isVisible()) wanted += item.widget->sizeHint().height() + 8;
        }
    }
    const int height = std::max(0, std::min(wanted, parentWidget()->height() - kToastBarGap - 20));
    setFixedHeight(height);
    move((parentWidget()->width() - width) / 2, parentWidget()->height() - kToastBarGap - height);
}

}  // namespace mss::ui
