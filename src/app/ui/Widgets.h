#pragma once

#include <QColor>
#include <QFrame>
#include <QList>
#include <QPoint>
#include <QPushButton>
#include <QToolButton>
#include <QWidget>

#include "mss/core/Types.h"

class QFileDialog;

class QLabel;
class QTimer;
class QSlider;
class QVBoxLayout;

namespace mss::ui {

class Label : public QWidget {
public:
    explicit Label(const QString& text, QWidget* parent = nullptr);
    void setText(const QString& text);
    void setRole(const QString& role);   // mono | muted | dim | amber | danger
    [[nodiscard]] QLabel* label() const { return label_; }

private:
    QLabel* label_ = nullptr;
};

// The file picker's filter, built from the extensions the player accepts.
QString mediaDialogFilter();

// The dialog the app uses to open a file, built but not shown. One definition so
// the picker and the screenshot pass cannot drift apart.
QFileDialog* makeMediaDialog(QWidget* parent, const QString& caption);

// One entry point for "pick a media file". It always builds a real
// QFileDialog in ExistingFile mode, starts in the last folder used, and stores
// the folder it ended in. Returns an empty string when the user cancels.
QString pickMediaFile(QWidget* parent, const QString& caption);

class Btn : public QPushButton {
public:
    enum Kind { Default, Primary, Bare, Danger };
    explicit Btn(const QString& text, Kind kind = Default, QWidget* parent = nullptr);
    void setIconName(const QString& name, int size = 15);
    void setKind(Kind kind);

private:
    void restyle();
    Kind kind_;
};

class IconBtn : public QToolButton {
public:
    IconBtn(const QString& iconName, const QString& tooltip, int size = 17, QWidget* parent = nullptr);
    void setIconName(const QString& name);
    void setTint(const QColor& color);

private:
    QString name_;
    int size_;
};

class Chip : public QPushButton {
public:
    explicit Chip(const QString& text, QWidget* parent = nullptr);
};

class Toggle : public QPushButton {
    Q_OBJECT
public:
    explicit Toggle(bool checked = false, QWidget* parent = nullptr);
    void setCheckedSilent(bool value);

protected:
    void paintEvent(QPaintEvent* event) override;
};

class KnobRow : public QWidget {
    Q_OBJECT
public:
    KnobRow(const QString& label, double minimum, double maximum, double value, const QString& suffix = {},
            QWidget* parent = nullptr);
    [[nodiscard]] double value() const;
    void setValue(double value);
    void setEnabledKnob(bool enabled);
    [[nodiscard]] bool knobEnabled() const;

signals:
    void valueChanged(double value);
    void toggled(bool enabled);

private:
    QLabel* name_ = nullptr;
    QLabel* readout_ = nullptr;
    QSlider* slider_ = nullptr;
    Toggle* toggle_ = nullptr;
    double minimum_ = 0.0;
    double maximum_ = 100.0;
    QString suffix_;
};

class SectionHead : public QWidget {
public:
    SectionHead(const QString& title, const QString& note = {}, QWidget* parent = nullptr);
};

class Card : public QFrame {
public:
    explicit Card(QWidget* parent = nullptr);
};

class PosterCard : public QWidget {
    Q_OBJECT
public:
    explicit PosterCard(const QString& title, const QString& subtitle, const QString& thumbPath,
                        double progress, bool favorite, QWidget* parent = nullptr);
    void setSelected(bool selected);

signals:
    void activated();
    void contextMenuRequested(const QPoint& globalPos);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QString title_;
    QString subtitle_;
    QString thumb_;
    double progress_ = 0.0;
    bool favorite_ = false;
    bool hovered_ = false;
    bool selected_ = false;
};

class ToastHost : public QWidget {
    Q_OBJECT
public:
    explicit ToastHost(QWidget* parent = nullptr);
    void showToast(const QString& title, const QString& body = {}, bool warning = false, int timeoutMs = 5000);

protected:
    void resizeEvent(QResizeEvent* event) override;
    // The host is not in a layout, so the window resizing does not move it: it
    // follows the parent itself, or a toast stays where the old window ended.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // One card per message title. A tap that repeats - three taps on +, two
    // folders in a row - updates the card that is already there instead of
    // stacking a new one over the picture.
    struct Item {
        QWidget* widget = nullptr;
        QLabel* titleLabel = nullptr;
        QLabel* bodyLabel = nullptr;
        QTimer* timer = nullptr;
        QString title;
    };
    void removeItem(QWidget* card);
    void relayout();
    QVBoxLayout* layout_ = nullptr;
    QList<Item> items_;
};

}  // namespace mss::ui
