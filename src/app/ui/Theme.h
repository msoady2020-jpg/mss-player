#pragma once

#include <QColor>
#include <QFont>
#include <QString>

namespace mss::ui {

// Design tokens carried over from the MSS Player 2.0.0 reference (index.css):
// Graphite Black surfaces with Amber Gold accents, hairline borders and mono
// labels. Every colour the UI uses comes from here, so a theme change is local.
struct Colors {
    QColor ink{"#08090b"};
    QColor panel{"#101216"};
    QColor raised{"#16191f"};
    QColor line{"#23262c"};
    QColor line2{"#2e323a"};
    QColor txt{"#e7e9ec"};
    QColor mut{"#878e98"};
    QColor mut2{"#5f6670"};
    QColor amber{"#e0a33e"};
    QColor amber2{"#f2c879"};
    QColor amberDim{"#6d5227"};
    QColor danger{"#d8564a"};
    QColor success{"#4caf7d"};
};

class Theme {
public:
    static Theme& instance();

    void setHighContrast(bool enabled);
    void setRtl(bool rtl);
    [[nodiscard]] bool rtl() const { return rtl_; }

    [[nodiscard]] const Colors& colors() const { return colors_; }
    [[nodiscard]] QString styleSheet() const;

    [[nodiscard]] QFont uiFont(int pixelSize, int weight = QFont::Normal) const;
    [[nodiscard]] QFont displayFont(int pixelSize, int weight = QFont::DemiBold) const;
    [[nodiscard]] QFont monoFont(int pixelSize, int weight = QFont::Normal) const;

    static QString hex(const QColor& color);
    static QString rgba(const QColor& color, double alpha);

private:
    Theme() = default;
    Colors colors_;
    bool highContrast_ = false;
    bool rtl_ = false;
};

}  // namespace mss::ui
