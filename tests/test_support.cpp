#include "test_framework.h"

namespace mss_test {

std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

int& failureCount() {
    static int failures = 0;
    return failures;
}

}  // namespace mss_test
