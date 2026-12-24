#pragma once

#include <string>
#include <vector>

namespace mss::media {

// Names of the DLLs a Windows PE file imports, read straight from its import
// table. Empty when the file is not a PE file or has no imports. Portable on
// purpose: it is pure parsing, so the behaviour can be tested anywhere.
std::vector<std::string> peImportNames(const std::string& path);

}  // namespace mss::media
