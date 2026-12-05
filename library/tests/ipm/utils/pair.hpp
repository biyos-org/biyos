#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/block/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <array>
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
    Real step(Span, Span, Real) const noexcept override { return kInfinity; }
    Real dual_step(Span, Span, Real) const noexcept override { return kInfinity; }
    Real complementarity(Span, Span) const noexcept override { return 0.0; }
    void gaps(Span u, Span w, Real mu, std::span<Real> out) const noexcept override
    {
        out[0] = u[0] * w[0] - mu;
        out[1] = u[1] * w[1] - 2.0 * mu;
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
    void reset(Span, Real, Real, std::span<Real>) const noexcept override {}

    static constexpr std::array kSigma{2.0, 0.5, 1.0};
};

}
