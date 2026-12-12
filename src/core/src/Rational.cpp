#include "studio/core/Rational.h"

#include <limits>
#include <numeric>
#include <stdexcept>

#if defined(_MSC_VER) && defined(_M_X64)
#include <intrin.h>
#endif

namespace studio::core {
namespace {

constexpr std::int64_t kInt64Min = std::numeric_limits<std::int64_t>::min();
constexpr std::uint64_t kInt64MaxU = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());

struct U128 {
    std::uint64_t hi;
    std::uint64_t lo;
};

U128 mulWide(std::uint64_t a, std::uint64_t b) {
#if defined(_MSC_VER) && defined(_M_X64)
    U128 r{};
    r.lo = _umul128(a, b, &r.hi);
    return r;
#elif defined(__SIZEOF_INT128__)
    const unsigned __int128 p = static_cast<unsigned __int128>(a) * b;
    return {static_cast<std::uint64_t>(p >> 64), static_cast<std::uint64_t>(p)};
#else
#error "No 128-bit multiply available for this compiler/architecture"
#endif
}

// Precondition: n.hi < d (so the quotient fits in 64 bits).
std::uint64_t divWide(U128 n, std::uint64_t d, std::uint64_t& remainder) {
#if defined(_MSC_VER) && defined(_M_X64)
    return _udiv128(n.hi, n.lo, d, &remainder);
#elif defined(__SIZEOF_INT128__)
    const unsigned __int128 v = (static_cast<unsigned __int128>(n.hi) << 64) | n.lo;
    remainder = static_cast<std::uint64_t>(v % d);
    return static_cast<std::uint64_t>(v / d);
#endif
}

std::uint64_t magnitude(std::int64_t v) noexcept {
    return v < 0 ? 0ULL - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
}

std::uint64_t checkedMul(std::uint64_t a, std::uint64_t b) {
    const U128 p = mulWide(a, b);
    if (p.hi != 0) {
        throw std::overflow_error("rescale: timebase product overflows 64 bits");
    }
    return p.lo;
}

}  // namespace

Rational::Rational(std::int64_t num, std::int64_t den) {
    if (den == 0) {
        throw std::invalid_argument("Rational: denominator is zero");
    }
    if (num == kInt64Min || den == kInt64Min) {
        throw std::invalid_argument("Rational: INT64_MIN is not representable after normalization");
    }
    if (den < 0) {
        num = -num;
        den = -den;
    }
    const std::int64_t g = std::gcd(num, den);  // g >= 1 because den != 0
    num_ = num / g;
    den_ = den / g;
}

std::int64_t rescale(std::int64_t value, Rational from, Rational to, Rounding rounding) {
    if (to.num() == 0) {
        throw std::invalid_argument("rescale: target timebase is zero");
    }
    if (value == 0 || from.num() == 0) {
        return 0;
    }

    // Denominators are positive after normalization, so the sign comes from
    // the value and the two numerators.
    const bool negative = (value < 0) != (from.num() < 0) != (to.num() < 0);

    // value * (from.num / from.den) / (to.num / to.den)
    //   = value * (from.num * to.den) / (from.den * to.num)
    std::uint64_t b = checkedMul(magnitude(from.num()), static_cast<std::uint64_t>(to.den()));
    std::uint64_t c = checkedMul(static_cast<std::uint64_t>(from.den()), magnitude(to.num()));
    const std::uint64_t g = std::gcd(b, c);
    b /= g;
    c /= g;

    const U128 n = mulWide(magnitude(value), b);
    if (n.hi >= c) {
        throw std::overflow_error("rescale: result does not fit in int64");
    }

    std::uint64_t rem = 0;
    std::uint64_t q = divWide(n, c, rem);

    if (rem != 0) {
        bool awayFromZero = false;
        switch (rounding) {
            case Rounding::TowardZero: awayFromZero = false; break;
            case Rounding::Down: awayFromZero = negative; break;
            case Rounding::Up: awayFromZero = !negative; break;
            case Rounding::NearestHalfAwayFromZero: awayFromZero = rem >= c - rem; break;
        }
        if (awayFromZero) {
            if (q == std::numeric_limits<std::uint64_t>::max()) {
                throw std::overflow_error("rescale: result does not fit in int64");
            }
            ++q;
        }
    }

    const std::uint64_t limit = negative ? kInt64MaxU + 1 : kInt64MaxU;
    if (q > limit) {
        throw std::overflow_error("rescale: result does not fit in int64");
    }
    return negative ? static_cast<std::int64_t>(0ULL - q) : static_cast<std::int64_t>(q);
}

}  // namespace studio::core
