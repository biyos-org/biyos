#pragma once

#include "core/numbers.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <compare>
#include <cstdint>
#include <cstdlib>
#include <limits>

namespace biyos::cones
{

class Wide
{
  public:
    Wide() noexcept = default;
    Wide(Real value) noexcept : Wide(value, 0) {}

    Wide(Real value, int exponent) noexcept : part_(value), exponent_(edge(value))
    {
        if (std::isnormal(value))
        {
            const auto bits = std::bit_cast<std::uint64_t>(value);
            part_ = std::bit_cast<Real>((bits & ~kField) | kHalf);
            exponent_ = exponent + static_cast<int>((bits & kField) >> kDigits) - kBias;
        }
        else if (std::fpclassify(value) == FP_SUBNORMAL)
        {
            *this = Wide(std::ldexp(value, -kLeast), exponent + kLeast);
        }
    }

    Real part() const noexcept { return part_; }

    int exponent() const noexcept { return exponent_; }

    Real at(int exponent) const noexcept
    {
        const int shift = exponent_ - exponent;
        return std::abs(shift) <= -kLeast ? part_ * power_of(shift) : std::ldexp(part_, shift);
    }

    Real value() const noexcept { return at(0); }

    friend int shared(const Wide &a, const Wide &b) noexcept
    {
        return (std::max)(a.exponent_, b.exponent_);
    }

    friend Wide operator-(const Wide &a) noexcept { return {-a.part_, a.exponent_}; }

    friend Wide operator+(const Wide &a, const Wide &b) noexcept
    {
        const int exponent = shared(a, b);
        return {a.at(exponent) + b.at(exponent), exponent};
    }

    friend Wide operator-(const Wide &a, const Wide &b) noexcept { return a + -b; }

    friend Wide operator*(const Wide &a, const Wide &b) noexcept
    {
        return {a.part_ * b.part_, a.exponent_ + b.exponent_};
    }

    friend Wide operator/(const Wide &a, const Wide &b) noexcept
    {
        return {a.part_ / b.part_, a.exponent_ - b.exponent_};
    }

    friend std::partial_ordering operator<=>(const Wide &a, const Wide &b) noexcept
    {
        const int exponent = shared(a, b);
        return a.at(exponent) <=> b.at(exponent);
    }

    friend Wide lesser(const Wide &a, const Wide &b) noexcept
    {
        return std::isnan(b.part_) || b < a ? b : a;
    }

    friend Wide larger(const Wide &a, const Wide &b) noexcept
    {
        return std::isnan(b.part_) || b > a ? b : a;
    }

  private:
    static constexpr int kDigits = std::numeric_limits<Real>::digits - 1;
    static constexpr int kLeast = std::numeric_limits<Real>::min_exponent;
    static constexpr int kBias = 1 - kLeast;
    static constexpr int kLimit = 1 << 24;
    static constexpr std::uint64_t kField = std::uint64_t{0x7ff} << kDigits;
    static constexpr std::uint64_t kHalf = std::uint64_t{kBias} << kDigits;

    static int edge(Real value) noexcept { return std::isfinite(value) ? -kLimit : kLimit; }

    static Real power_of(int exponent) noexcept
    {
        return std::bit_cast<Real>(static_cast<std::uint64_t>(exponent + kBias + 1) << kDigits);
    }

    Real part_ = 0.0;
    int exponent_ = -kLimit;
};

Wide norm_of(const Wide &a, const Wide &b) noexcept;
Real log_of(const Wide &value) noexcept;
Wide exp_of(Real power) noexcept;

}
