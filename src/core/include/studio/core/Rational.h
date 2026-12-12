#pragma once

// Exact rational numbers and timestamp rescaling.
//
// Persistent time values in StudioApp are integers paired with a rational
// timebase (seconds per tick), e.g. 1001/30000 for 29.97 fps or 1/48000 for
// audio samples. rescale() converts between timebases exactly, with an
// explicit rounding mode, and throws instead of silently overflowing.

#include <cstdint>

namespace studio::core {

enum class Rounding {
    TowardZero,
    Down,                     // toward negative infinity
    Up,                       // toward positive infinity
    NearestHalfAwayFromZero,  // 2.5 -> 3, -2.5 -> -3
};

class Rational {
public:
    // Normalized on construction: den > 0 and gcd(|num|, den) == 1.
    // Throws std::invalid_argument if den == 0 or either part is INT64_MIN.
    Rational(std::int64_t num, std::int64_t den);

    [[nodiscard]] constexpr std::int64_t num() const noexcept { return num_; }
    [[nodiscard]] constexpr std::int64_t den() const noexcept { return den_; }

    friend constexpr bool operator==(const Rational&, const Rational&) noexcept = default;

private:
    std::int64_t num_;
    std::int64_t den_;
};

// Converts `value` ticks of timebase `from` into ticks of timebase `to`:
//   value * from / to, rounded as requested.
// Throws std::invalid_argument if `to` is zero, and std::overflow_error if
// an intermediate factor or the result does not fit in int64.
[[nodiscard]] std::int64_t rescale(std::int64_t value, Rational from, Rational to,
                                   Rounding rounding = Rounding::NearestHalfAwayFromZero);

}  // namespace studio::core
