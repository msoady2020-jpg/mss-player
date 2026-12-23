#pragma once

// Tiny dependency-free test harness. One binary, a static registry of cases,
// a non-zero exit code when anything fails.

#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>
#include <sstream>
#include <vector>

namespace mss_test {

struct Case {
    const char* name;
    void (*fn)();
};

std::vector<Case>& registry();
int& failureCount();

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline std::string toString(bool value) { return value ? "true" : "false"; }
inline std::string toString(const std::string& value) { return value; }
inline std::string toString(const char* value) { return value ? value : "(null)"; }
template <typename T>
std::string toString(const T& value) {
    std::ostringstream out;
    out << value;
    return out.str();
}

inline void reportFailure(const char* file, int line, const std::string& message) {
    ++failureCount();
    std::cerr << "FAIL " << file << ":" << line << "  " << message << '\n';
}

}  // namespace mss_test

#define TEST(name)                                                   \
    static void name();                                              \
    static ::mss_test::Registrar mss_reg_##name(#name, name);        \
    static void name()

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) ::mss_test::reportFailure(__FILE__, __LINE__, #cond);             \
    } while (0)

#define CHECK_EQ(actual, expected)                                                                 \
    do {                                                                                           \
        const auto mss_a = (actual);                                                               \
        const auto mss_e = (expected);                                                             \
        if (!(mss_a == mss_e)) {                                                                   \
            ::mss_test::reportFailure(__FILE__, __LINE__,                                          \
                                      std::string(#actual) + " == " + #expected + "  (got '" +      \
                                          ::mss_test::toString(mss_a) + "', want '" +               \
                                          ::mss_test::toString(mss_e) + "')");                     \
        }                                                                                          \
    } while (0)

#define CHECK_NEAR(actual, expected, tolerance)                                                     \
    do {                                                                                            \
        const double mss_a = static_cast<double>(actual);                                            \
        const double mss_e = static_cast<double>(expected);                                          \
        if (std::fabs(mss_a - mss_e) > (tolerance)) {                                                \
            ::mss_test::reportFailure(__FILE__, __LINE__,                                            \
                                      std::string(#actual) + " ~= " + #expected + "  (got " +         \
                                          std::to_string(mss_a) + ", want " +                        \
                                          std::to_string(mss_e) + ")");                              \
        }                                                                                            \
    } while (0)

#define CHECK_THROWS_FALSE(expr) CHECK(!(expr))
