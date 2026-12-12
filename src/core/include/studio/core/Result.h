#pragma once

// Error values for expected failures (missing file, cancelled job, bad input).
// Programming errors still throw (std::logic_error and friends).
//
// Error::message is technical detail for logs and diagnostics, not user-facing
// text; the UI maps ErrorCode + context to an actionable message.
//
// A small stand-in for std::expected, which MSVC offers only in C++23 mode.

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace studio::core {

enum class ErrorCode {
    InvalidArgument,
    NotFound,
    AlreadyExists,
    Cancelled,
    IoError,
    Unsupported,
    Internal,
};

[[nodiscard]] std::string_view toString(ErrorCode code) noexcept;

struct Error {
    ErrorCode code = ErrorCode::Internal;
    std::string message;
};

template <class T>
class [[nodiscard]] Result {
public:
    Result(T value) : state_(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : state_(std::in_place_index<1>, std::move(error)) {}

    [[nodiscard]] bool ok() const noexcept { return state_.index() == 0; }
    explicit operator bool() const noexcept { return ok(); }

    [[nodiscard]] T& value() & {
        requireOk();
        return std::get<0>(state_);
    }
    [[nodiscard]] const T& value() const& {
        requireOk();
        return std::get<0>(state_);
    }
    [[nodiscard]] T&& value() && {
        requireOk();
        return std::get<0>(std::move(state_));
    }
    [[nodiscard]] const Error& error() const {
        if (ok()) throw std::logic_error("Result::error() called on a success value");
        return std::get<1>(state_);
    }

private:
    void requireOk() const {
        if (!ok()) throw std::logic_error("Result::value() called on an error: " + std::get<1>(state_).message);
    }

    std::variant<T, Error> state_;
};

template <>
class [[nodiscard]] Result<void> {
public:
    Result() = default;
    Result(Error error) : error_(std::move(error)) {}

    [[nodiscard]] bool ok() const noexcept { return !error_.has_value(); }
    explicit operator bool() const noexcept { return ok(); }

    [[nodiscard]] const Error& error() const {
        if (ok()) throw std::logic_error("Result::error() called on a success value");
        return *error_;
    }

private:
    std::optional<Error> error_;
};

}  // namespace studio::core
