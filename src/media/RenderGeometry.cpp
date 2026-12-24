#include "mss/media/RenderGeometry.h"

#include <algorithm>
#include <cmath>

namespace mss::media {

FrameSize fboSizeFor(int widgetWidth, int widgetHeight, double devicePixelRatio) {
    const double ratio = devicePixelRatio > 0.0 ? devicePixelRatio : 1.0;
    const double width = std::round(static_cast<double>(std::max(0, widgetWidth)) * ratio);
    const double height = std::round(static_cast<double>(std::max(0, widgetHeight)) * ratio);
    FrameSize size;
    size.width = static_cast<int>(std::max(1.0, width));
    size.height = static_cast<int>(std::max(1.0, height));
    return size;
}

}  // namespace mss::media
