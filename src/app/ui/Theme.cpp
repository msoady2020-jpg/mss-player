#include "ui/Theme.h"

#include <QFontDatabase>

namespace mss::ui {

Theme& Theme::instance() {
    static Theme theme;
    return theme;
}

void Theme::setHighContrast(bool enabled) {
    highContrast_ = enabled;
    colors_ = Colors{};
    if (enabled) {
        colors_.txt = QColor("#ffffff");
        colors_.mut = QColor("#c9ced6");
        colors_.line = QColor("#4a505a");
        colors_.amber = QColor("#ffb347");
    }
}

void Theme::setRtl(bool rtl) { rtl_ = rtl; }

QString Theme::hex(const QColor& color) { return color.name(QColor::HexRgb); }

QString Theme::rgba(const QColor& color, double alpha) {
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(alpha, 0, 'f', 3);
}

QFont Theme::uiFont(int pixelSize, int weight) const {
    QFont font(QStringLiteral("IBM Plex Sans Condensed"));
    font.setPixelSize(pixelSize);
    font.setWeight(static_cast<QFont::Weight>(weight));
    font.setStyleStrategy(QFont::PreferAntialias);
    if (!QFontDatabase::families().contains(font.family())) {
        font.setFamily(QStringLiteral("Segoe UI"));
    }
    return font;
}

QFont Theme::displayFont(int pixelSize, int weight) const {
    QFont font = uiFont(pixelSize, weight);
    font.setCapitalization(QFont::AllUppercase);
    font.setLetterSpacing(QFont::AbsoluteSpacing, 0.6);
    return font;
}

QFont Theme::monoFont(int pixelSize, int weight) const {
    QFont font(QStringLiteral("IBM Plex Mono"));
    font.setPixelSize(pixelSize);
    font.setWeight(static_cast<QFont::Weight>(weight));
    if (!QFontDatabase::families().contains(font.family())) {
        font.setFamily(QStringLiteral("Consolas"));
    }
    return font;
}

QString Theme::styleSheet() const {
    const Colors& c = colors_;
    QString sheet = QStringLiteral(R"(
QWidget { background: transparent; color: %1; font-size: 13px; }
QMainWindow, QDialog { background: %2; }
QWidget#Root { background: %2; }
QWidget#TitleBar { background: %3; border-bottom: 1px solid %4; }
QWidget#Rail { background: %3; border-right: 1px solid %4; }
QWidget#Page { background: %2; }
QFrame#Card { background: %3; border: 1px solid %4; }
QFrame#Panel { background: %3; border: 1px solid %4; }
QFrame#Hairline { background: %4; max-height: 1px; min-height: 1px; border: none; }

QLabel { background: transparent; }
QLabel#MonoLabel { color: %5; font-size: 9px; letter-spacing: 1.4px; }
QLabel#Muted { color: %6; }
QLabel#Dim { color: %7; }
QLabel#Amber { color: %8; }
QLabel#Danger { color: %9; }
QLabel#PageTitle { color: %1; }
QLabel#HeroTitle { color: %1; }

QPushButton { background: transparent; border: 1px solid %4; color: %1; padding: 7px 12px; }
QPushButton:hover { border-color: %8; color: %8; }
QPushButton:pressed { background: %10; }
QPushButton:disabled { color: %7; border-color: %11; }
QPushButton[kind="primary"] { background: %8; border-color: %8; color: %2; font-weight: 600; }
QPushButton[kind="primary"]:hover { background: %12; border-color: %12; color: %2; }
QPushButton[kind="bare"] { border: none; padding: 4px 6px; color: %6; }
QPushButton[kind="bare"]:hover { color: %1; }
QPushButton[kind="danger"] { border-color: %9; color: %9; }
QPushButton[kind="danger"]:hover { background: %9; color: %2; }
QPushButton[kind="chip"] { border: 1px solid %4; padding: 4px 9px; color: %6; }
QPushButton[kind="chip"]:checked { border-color: %8; color: %8; background: %10; }

QToolButton { background: transparent; border: none; padding: 4px; }
QToolButton:hover { background: %10; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background: %13; border: 1px solid %4; padding: 5px 8px; color: %1;
    selection-background-color: %8; selection-color: %2;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border-color: %8; }
QComboBox::drop-down { border: none; width: 18px; }
QComboBox QAbstractItemView { background: %3; border: 1px solid %4; selection-background-color: %10; }

QSlider::groove:horizontal { height: 3px; background: %11; }
QSlider::sub-page:horizontal { background: %8; height: 3px; }
QSlider::handle:horizontal { width: 11px; height: 11px; margin: -4px 0; background: %1; border-radius: 0; }
QSlider::handle:horizontal:hover { background: %8; }
QSlider::handle:horizontal:disabled { background: %7; }

QScrollBar:vertical { background: transparent; width: 9px; margin: 0; }
QScrollBar::handle:vertical { background: %4; min-height: 30px; border-radius: 4px; }
QScrollBar::handle:vertical:hover { background: %14; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QScrollBar:horizontal { background: transparent; height: 9px; }
QScrollBar::handle:horizontal { background: %4; min-width: 30px; border-radius: 4px; }

QListWidget, QTreeWidget, QTableWidget { background: %2; border: none; outline: none; }
QListWidget::item { padding: 4px 6px; }
QListWidget::item:selected { background: %10; color: %8; }
QHeaderView::section { background: %3; color: %5; border: none; border-bottom: 1px solid %4; padding: 6px; }

QToolTip { background: %3; color: %1; border: 1px solid %4; padding: 4px; }
QMenu { background: %3; border: 1px solid %4; padding: 4px; }
QMenu::item { padding: 5px 18px; }
QMenu::item:selected { background: %10; color: %8; }
QSplitter::handle { background: %4; width: 1px; }
)")
        .arg(hex(c.txt), hex(c.ink), hex(c.panel), hex(c.line), hex(c.mut2), hex(c.mut), hex(c.mut2),
             hex(c.amber), hex(c.danger), rgba(c.amber, 0.10), hex(c.line2), hex(c.amber2), hex(c.raised),
             hex(c.line2));
    if (rtl_) {
        sheet += QStringLiteral("\nQWidget { direction: rtl; }\n");
    }
    return sheet;
}

}  // namespace mss::ui
