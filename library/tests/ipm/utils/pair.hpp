#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/block/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

class Pair final : public ipm::Block
{
  public:
    using Span = std::span<const Real>;

    Pair(std::vector<Index> columns, std::vector<Real> signs)
        : Block({.columns = std::move(columns), .signs = std::move(signs), .offsets = {0.0, 0.0}},
                linalg::Pattern(2, {0, 2, 3}, {0, 1, 1}))
    {
    }

    Index degree() const noexcept override { return 2; }
    bool interior(Span) const noexcept override { return true; }
    bool dual_interior(Span) const noexcept override { return true; }
    Real step(Span u, Span du, Real fraction) const noexcept override
    {
        return boundary(u, du, fraction);
    }
    Real dual_step(Span w, Span dw, Real fraction) const noexcept override
    {
        return boundary(w, dw, fraction);
    }
    Real complementarity(Span u, Span w) const noexcept override
    {
        return u[0] * w[0] + u[1] * w[1];
    }
    Real centrality(Span u, Span w, Real average) const noexcept override
    {
        return complementarity(u, w) / (2.0 * average);
    }
    Real barrier(Span u) const noexcept override { return -std::log(u[0] * u[0] - u[1] * u[1]); }
    Real magnitude(Span u) const noexcept override { return std::abs(barrier(u)); }
    Real slope(Span u, Span du) const noexcept override
    {
        return -2.0 * (u[0] * du[0] - u[1] * du[1]) / (u[0] * u[0] - u[1] * u[1]);
    }
    void gaps(Span u, Span w, Real mu, std::span<Real> out) const noexcept override
    {
        out[0] = u[0] * w[0] - mu;
        out[1] = u[1] * w[1] - 2.0 * mu;
    }
    void rounding(Span, Span, std::span<Real> out) const noexcept override
    {
        std::ranges::fill(out, 0.0);
    }
    void scale(Span, Span, std::span<Real> values) const noexcept override
    {
        std::ranges::copy(kSigma, values.begin());
    }
    void right_side(Span u, Span w, Real mu, std::span<Real> out) const noexcept override
    {
        out[0] = w[0] - mu * u[1];
        out[1] = w[1] + mu * u[0];
    }
    void reset(Span, Real mu, Real deviation, std::span<Real> w) const noexcept override
    {
        w[0] = (std::max)(w[0], std::abs(w[1]) + mu / deviation);
    }

    static constexpr std::array kSigma{2.0, 0.5, 1.0};

  private:
    static Real boundary(Span v, Span dv, Real fraction) noexcept
    {
        Real alpha = kInfinity;
        for (const Real sign : {1.0, -1.0})
        {
            const Real slope = dv[0] + sign * dv[1];
            if (slope < 0.0)
            {
                alpha = (std::min)(alpha, -fraction * (v[0] + sign * v[1]) / slope);
            }
        }
        return alpha;
    }
};

}
