#include "ipm/pairs/penalty.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/relaxation.hpp"
#include "ipm/newton/entries.hpp"
#include "ipm/pairs/pairs.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm
{

using newton::Entries;

namespace
{

constexpr Real kStart = 1.0;

struct Overlay
{
    linalg::Pattern pattern;
    std::vector<Offset> kept;
    std::vector<Offset> cross;
};

Side relaxed_side(const Side &side,
                  std::span<const Band> own,
                  const Tolerances &tolerances) noexcept
{
    const Band band = own[to_size(side.variable)];
    const Real bound = side.sign > 0.0 ? relaxed_lower(side.bound, band, tolerances)
                                       : relaxed_upper(side.bound, band, tolerances);
    return {.variable = side.variable, .sign = side.sign, .bound = bound};
}

std::vector<Pair> relaxed_pairs(std::span<const Pair> pairs,
                                std::span<const Band> own,
                                const Tolerances &tolerances)
{
    std::vector<Pair> moved;
    moved.reserve(pairs.size());
    for (const Pair &pair : pairs)
    {
        moved.push_back({.p = relaxed_side(pair.p, own, tolerances),
                         .q = relaxed_side(pair.q, own, tolerances)});
    }
    return moved;
}

Entries cross_entries(std::span<const Pair> pairs)
{
    Entries entries;
    entries.reserve(pairs.size());
    for (const Pair &pair : pairs)
    {
        entries.push_back(newton::lower(pair.p.variable, pair.q.variable));
    }
    return entries;
}

Overlay overlay_of(const linalg::Pattern &inner, std::span<const Pair> pairs)
{
    const Entries kept = newton::hessian_entries(inner);
    const Entries cross = cross_entries(pairs);
    linalg::Pattern pattern = newton::pattern_of(inner.size(), {kept, cross});
    std::vector<Offset> kept_slots = newton::slots_of(pattern, kept);
    std::vector<Offset> cross_slots = newton::slots_of(pattern, cross);
    return {.pattern = std::move(pattern),
            .kept = std::move(kept_slots),
            .cross = std::move(cross_slots)};
}

}

class Penalized final : public Problem
{
  public:
    Penalized(Problem &inner, std::span<const Pair> pairs, const Tolerances &tolerances);

    Shape shape() const override;
    Bounds variable_bounds() const override;
    Bounds row_bounds() const override;
    MultiplierStarts multiplier_starts() const override;
    const linalg::Columns &jacobian_pattern() const override;
    const linalg::Pattern &hessian_pattern() const override;

    Real objective(std::span<const Real> x) override;
    void gradient(std::span<const Real> x, std::span<Real> g) override;
    void rows(std::span<const Real> x, std::span<Real> values) override;
    Real trial(std::span<const Real> x, std::span<Real> values) override;
    void jacobian(std::span<const Real> x, std::span<Real> values) override;
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real> weights,
                 std::span<Real> values) override;
    bool reweight(const Standing &standing, std::span<const Real> x) override;
    std::optional<Real> restoration_scale(std::span<const Real> jacobian) const override;
    bool linear() const override;

  private:
    Real charge(std::span<const Real> x) const noexcept;

    Problem &inner_;
    std::vector<Pair> pairs_;
    Overlay overlay_;
    std::vector<Real> bare_;
    Real penalty_ = kStart;
};

Penalized::Penalized(Problem &inner, std::span<const Pair> pairs, const Tolerances &tolerances)
    : inner_(inner), pairs_(relaxed_pairs(pairs, inner.variable_bounds().own, tolerances)),
      overlay_(overlay_of(inner.hessian_pattern(), pairs)), bare_(overlay_.kept.size())
{
}

Shape Penalized::shape() const
{
    return inner_.shape();
}

Bounds Penalized::variable_bounds() const
{
    return inner_.variable_bounds();
}

Bounds Penalized::row_bounds() const
{
    return inner_.row_bounds();
}

MultiplierStarts Penalized::multiplier_starts() const
{
    return inner_.multiplier_starts();
}

const linalg::Columns &Penalized::jacobian_pattern() const
{
    return inner_.jacobian_pattern();
}

const linalg::Pattern &Penalized::hessian_pattern() const
{
    return overlay_.pattern;
}

Real Penalized::objective(std::span<const Real> x)
{
    return inner_.objective(x) + charge(x);
}

void Penalized::gradient(std::span<const Real> x, std::span<Real> g)
{
    inner_.gradient(x, g);
    for (const auto &[p, q] : pairs_)
    {
        g[to_size(p.variable)] += penalty_ * p.sign * value_of(q, x);
        g[to_size(q.variable)] += penalty_ * q.sign * value_of(p, x);
    }
}

void Penalized::rows(std::span<const Real> x, std::span<Real> values)
{
    inner_.rows(x, values);
}

Real Penalized::trial(std::span<const Real> x, std::span<Real> values)
{
    return inner_.trial(x, values) + charge(x);
}

void Penalized::jacobian(std::span<const Real> x, std::span<Real> values)
{
    inner_.jacobian(x, values);
}

void Penalized::hessian(std::span<const Real> x,
                        Real weight,
                        std::span<const Real> weights,
                        std::span<Real> values)
{
    inner_.hessian(x, weight, weights, bare_);
    std::ranges::fill(values, 0.0);
    for (std::size_t k = 0; k < bare_.size(); ++k)
    {
        values[to_size(overlay_.kept[k])] = bare_[k];
    }
    for (std::size_t k = 0; k < pairs_.size(); ++k)
    {
        const Real curvature = pairs_[k].p.sign * pairs_[k].q.sign;
        values[to_size(overlay_.cross[k])] += weight * penalty_ * curvature;
    }
}

bool Penalized::reweight(const Standing &standing, std::span<const Real> x)
{
    return inner_.reweight(standing, x);
}

std::optional<Real> Penalized::restoration_scale(std::span<const Real> jacobian) const
{
    return inner_.restoration_scale(jacobian);
}

bool Penalized::linear() const
{
    return pairs_.empty() && inner_.linear();
}

Real Penalized::charge(std::span<const Real> x) const noexcept
{
    Real total = 0.0;
    for (const auto &[p, q] : pairs_)
    {
        total += value_of(p, x) * value_of(q, x);
    }
    return penalty_ * total;
}

Penalty::Penalty() = default;

Penalty::~Penalty() = default;

Problem &Penalty::do_prepare(Problem &inner,
                             std::span<const Pair> pairs,
                             const Tolerances &tolerances,
                             Timing)
{
    problem_ = std::make_unique<Penalized>(inner, pairs, tolerances);
    return *problem_;
}

}
