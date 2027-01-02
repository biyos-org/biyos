#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "quadratic.hpp"
#include "sinking.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

using Reals = std::vector<Real>;

inline constexpr std::size_t kWide = 100;
inline constexpr Bound kFree{.lower = -kInfinity, .upper = kInfinity};
inline constexpr Bound kBox{.lower = -1.0, .upper = 1.0};
inline constexpr Real kSteep = 1e8;
inline constexpr Real kNone = std::numeric_limits<Real>::quiet_NaN();

inline Quadratic hill()
{
    const std::vector<Bound> variables{kBox};
    return {{.linear = {0.0}, .quadratic = {-2.0}}, variables, {}};
}

template <class Kind = Quadratic> Kind free_hill(Real curve)
{
    const std::vector<Bound> variables{kFree};
    return {{.linear = {0.0}, .quadratic = {curve}}, variables, {}};
}

template <class Kind = Quadratic> Kind wide_hill(Real curve, const std::vector<Bound> &flat)
{
    std::vector<Bound> variables(kWide, {.lower = 0.0, .upper = kInfinity});
    std::ranges::copy(flat, variables.begin());
    Reals linear(kWide, 1.0);
    std::fill_n(linear.begin(), flat.size(), 0.0);
    Reals quadratic(kWide * kWide);
    quadratic[0] = curve;
    return {{.linear = std::move(linear), .quadratic = std::move(quadratic)}, variables, {}};
}

inline Reals wide_start()
{
    Reals start(kWide, 1.0);
    start[0] = 0.0;
    return start;
}

inline Quadratic ridge()
{
    const std::vector<Bound> variables(2, kFree);
    const std::vector<Row> rows{
        {.function = {.linear = {0.0, 1.0}, .quadratic = {-2.0, 0.0, 0.0, 0.0}},
         .bound = {.lower = 0.0, .upper = 0.0}}};
    return {{.linear = {0.0, 0.0}, .quadratic = {-2.0, 0.0, 0.0, 2.0}}, variables, rows};
}

template <class Kind = Quadratic> Kind square(Real value)
{
    const std::vector<Bound> variables{kFree};
    const std::vector<Row> rows{{.function = {.linear = {0.0}, .quadratic = {2.0}},
                                 .bound = {.lower = value, .upper = value}}};
    return {{.linear = {0.0}, .quadratic = {0.0}}, variables, rows};
}

inline Quadratic square_twice()
{
    const std::vector<Bound> variables(2, kFree);
    const Row row{.function = {.linear = {0.0, 0.0}, .quadratic = {2.0, 0.0, 0.0, 0.0}},
                  .bound = {.lower = 1.0, .upper = 1.0}};
    return {{.linear = {1.0, 0.0}, .quadratic = {0.0, 0.0, 0.0, 2.0}},
            variables,
            std::vector<Row>{row, row}};
}

inline Quadratic valley()
{
    const std::vector<Bound> variables(2, kFree);
    return {{.linear = {0.0, 0.0}, .quadratic = {2.0, 0.0, 0.0, 0.0}}, variables, {}};
}

template <class Kind = Quadratic> Kind steep_hill(Real curve = -2.0, Bound box = kBox)
{
    const std::vector<Bound> variables{box, {.lower = 0.0, .upper = kInfinity}};
    return {{.linear = {0.0, kSteep}, .quadratic = {curve, 0.0, 0.0, 0.0}}, variables, {}};
}

class Breaking final : public Quadratic
{
  public:
    using Quadratic::Quadratic;

    Real objective(std::span<const Real> x) override
    {
        return broken ? kNone : Quadratic::objective(x) - drop;
    }

    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real> weights,
                 std::span<Real> values) override
    {
        Quadratic::hessian(x, weight, weights, values);
        values[0] = convex ? std::abs(values[0]) : values[0];
    }

    bool broken = false;
    bool convex = false;
    Real drop = 0.0;
};

class Climbing final : public Quadratic
{
  public:
    using Quadratic::Quadratic;

    Real objective(std::span<const Real> x) override
    {
        const Real value = Quadratic::objective(moved(x));
        return value + risen_;
    }

    void gradient(std::span<const Real> x, std::span<Real> g) override
    {
        Quadratic::gradient(moved(x), g);
    }

    void rows(std::span<const Real> x, std::span<Real> values) override
    {
        Quadratic::rows(moved(x), values);
        for (Real &value : values)
        {
            value -= risen_;
        }
    }

    void jacobian(std::span<const Real> x, std::span<Real> values) override
    {
        Quadratic::jacobian(moved(x), values);
    }

    void climb() noexcept
    {
        top_ = last_;
        height_ += 0.5;
    }

  private:
    const Reals &moved(std::span<const Real> x)
    {
        last_ = x[0];
        const bool start = is_zero(x[0]);
        risen_ = start ? 0.0 : height_;
        moved_.assign(x.begin(), x.end());
        moved_[0] -= start ? 0.0 : top_;
        return moved_;
    }

    Reals moved_;
    Real last_ = 0.0;
    Real top_ = 0.0;
    Real height_ = 0.0;
    Real risen_ = 0.0;
};

inline Sinking capped_hill(Real curve)
{
    const std::vector<Bound> variables(2, kFree);
    const std::vector<Row> rows{
        {.function = {.linear = {0.0, 0.0}, .quadratic = {0.0, 0.0, 0.0, 2.0}},
         .bound = {.lower = -kInfinity, .upper = 0.5}}};
    return {{.linear = {0.0, 0.0}, .quadratic = {curve, 0.0, 0.0, 0.0}}, variables, rows};
}

inline Quadratic leaning()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = 2.0},
                                       {.lower = 0.0, .upper = 3.0},
                                       {.lower = -2.0, .upper = kInfinity}};
    const std::vector<Real> row{0.0, 0.0, -0.5, 0.0, 0.0, -1.5, -0.5, -1.5, 0.0};
    const std::vector<Row> rows{{.function = {.linear = {0.0, 0.0, 0.0}, .quadratic = row},
                                 .bound = {.lower = -3.0, .upper = -3.0}}};
    return {
        {.linear = {0.0, 0.0, 0.0}, .quadratic = {0.0, -3.0, 0.0, -3.0, 0.0, 0.0, 0.0, 0.0, 0.0}},
        variables,
        rows};
}

inline Quadratic narrow_ridge()
{
    constexpr Bound kNarrow{.lower = -2e-3, .upper = 2e-3};
    const std::vector<Bound> variables{kNarrow, kFree};
    const std::vector<Row> rows{
        {.function = {.linear = {0.0, 1.0}, .quadratic = {-1.0, 0.0, 0.0, 0.0}},
         .bound = {.lower = 0.0, .upper = 0.0}}};
    return {{.linear = {0.0, 1e5}, .quadratic = {-1.05e5, 0.0, 0.0, 0.0}}, variables, rows};
}

class Ledge final : public Quadratic
{
  public:
    using Quadratic::Quadratic;

    void rows(std::span<const Real> x, std::span<Real> values) override
    {
        Quadratic::rows(x, values);
        values[0] += is_zero(x[0]) ? 0.0 : 1.0;
    }
};

inline Ledge high_ledge()
{
    const std::vector<Bound> variables{kBox, {.lower = 0.0, .upper = kInfinity}, kFree};
    Reals bowl(9);
    bowl[8] = 2.0;
    const std::vector<Row> rows{{.function = {.linear = Reals(3), .quadratic = bowl},
                                 .bound = {.lower = -kInfinity, .upper = 0.5}}};
    Reals peak(9);
    peak[0] = -1e3;
    return {{.linear = {0.0, kSteep, 0.0}, .quadratic = peak}, variables, rows};
}

}
