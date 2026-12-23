#include "test_framework.h"

#include <cstring>

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (const auto& test : mss_test::registry()) {
        if (filter && std::strstr(test.name, filter) == nullptr) continue;
        ++run;
        std::cout << "[ RUN  ] " << test.name << '\n';
        test.fn();
    }
    std::cout << "[ DONE ] " << run << " tests, " << mss_test::failureCount() << " failures\n";
    return mss_test::failureCount() == 0 ? 0 : 1;
}
