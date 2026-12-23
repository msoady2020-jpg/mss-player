#pragma once

#include <optional>
#include <string>
#include <utility>

namespace mss {

// Small error carrier used across the core. Public APIs stay exception-free:
// anything that can fail returns a Result or a bool plus an out-parameter.
struct Error {
    std::string message;
    int code = 0;

    Error() = default;
    explicit Error(std::string msg, int c = 0) : message(std::move(msg)), code(c) {}
    [[nodiscard]] bool empty() const { return message.empty(); }
};

template <typename T>
class Result {
public:
    Result(T value) : value_(std::move(value)), ok_(true) {}
    Result(Error error) : error_(std::move(error)), ok_(false) {}

    [[nodiscard]] bool ok() const { return ok_; }
    explicit operator bool() const { return ok_; }

    [[nodiscard]] const T& value() const { return value_; }
    [[nodiscard]] T& value() { return value_; }
    [[nodiscard]] const Error& error() const { return error_; }

    [[nodiscard]] T valueOr(T fallback) const { return ok_ ? value_ : std::move(fallback); }

private:
    T value_{};
    Error error_;
    bool ok_ = false;
};

inline Result<bool> okResult() { return Result<bool>(true); }
inline Result<bool> failResult(std::string message, int code = 0) {
    return Result<bool>(Error(std::move(message), code));
}

}  // namespace mss
