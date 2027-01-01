#pragma once

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace biyos
{

inline bool halvable(Real value) noexcept
{
    return identical(2.0 * (value / 2.0), value);
}

inline Real half_unit(Real value) noexcept
{
    constexpr int kDigits = std::numeric_limits<Real>::digits;
    return is_zero(value) ? 0.0 : std::scalbn(1.0, std::ilogb(value) - kDigits);
}

inline Real sum_error(Real a, Real b) noexcept
{
    const Real sum = a + b;
    const Real part = sum - a;
    return (a - (sum - part)) + (b - part);
}

inline Real product_error(Real a, Real b) noexcept
{
    constexpr Real kLeast = 0x1p105 * kTiniest;
    constexpr Real kLost = std::numeric_limits<Real>::quiet_NaN();
    const Real product = a * b;
    const bool lost = std::fabs(product) < kLeast && !is_zero(a) && !is_zero(b);
    return lost ? kLost : std::fma(a, b, -product);
}

inline bool exact_sum(Real a, Real b) noexcept
{
    return is_zero(sum_error(a, b));
}

inline bool exact_product(Real a, Real b) noexcept
{
    return is_zero(product_error(a, b));
}

class ExactSum
{
  public:
    void reserve();
    void clear() noexcept;
    void add(Real value);
    void add_product(Real a, Real b);
    void add_product(Real a, Real b, Real c);

    bool known() const noexcept;
    int sign() const noexcept;
    Real value() const noexcept;

  private:
    using Limits = std::numeric_limits<Real>;
    static constexpr std::size_t kMost =
        Limits::max_exponent - Limits::min_exponent + Limits::digits;

    Real kept(Real error) noexcept;

    std::vector<Real> parts_;
    bool lost_ = false;
};

}
