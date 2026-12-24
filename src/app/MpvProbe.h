#pragma once

#include <string>

namespace mss::app {

// mode: 1 = request log messages, 2 = observe properties, 3 = both.
int runMpvProbe(const std::string& file, int mode);

}  // namespace mss::app
