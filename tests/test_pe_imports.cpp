#include <algorithm>
#include <cctype>
#include <string>

#include "mss/media/PeImports.h"
#include "test_framework.h"

using namespace mss;

namespace {

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

}  // namespace

TEST(pe_import_names_are_read_from_a_real_windows_dll) {
    // The Vulkan loader ships in packaging/windows/redist, so this parses a real
    // PE32+ image: the same code that names the missing dependency when libmpv
    // will not load.
    const std::string path = std::string(MSS_SOURCE_DIR) + "/packaging/windows/redist/vulkan-1.dll";
    const auto names = media::peImportNames(path);
    CHECK(!names.empty());
    CHECK(names.size() < 512);
    bool hasKernel32 = false;
    for (const auto& name : names) {
        if (lower(name) == "kernel32.dll") hasKernel32 = true;
    }
    CHECK(hasKernel32);
}

TEST(pe_import_names_are_empty_for_something_that_is_not_a_pe_file) {
    CHECK(media::peImportNames("/etc/hostname").empty());
    CHECK(media::peImportNames("/nonexistent/file.dll").empty());
}
