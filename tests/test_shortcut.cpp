#include "mss/platform/DesktopShortcut.h"

#include "test_framework.h"

using namespace mss;

TEST(a_shortcut_call_on_a_platform_without_shell_links_reports_failure) {
    // Only Windows can make a .lnk. Everywhere else the call has to say so
    // rather than return a path that does not exist.
    const platform::ShortcutResult result = platform::createDesktopShortcut("/tmp/mss-player");
#ifdef _WIN32
    (void)result;
#else
    CHECK(!result.created);
    CHECK(!result.error.empty());
    CHECK(!platform::desktopShortcutExists(result.path));
#endif
}
