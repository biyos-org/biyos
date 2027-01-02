#include "ipm/pairs/penalty.hpp"

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/text/text.hpp"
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

struct Overlay
{
    linalg::Pattern pattern;
    std::vector<Offset> kept;
    std::vector<Offset> cross;
};

struct Allowance
{
    Real p;
    Real q;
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

Side followed(const Side &given, const Side &base, const Bounds &box) noexcept
{
    const std::size_t at = to_size(base.variable);
    const bool below = base.sign > 0.0;
    const Real held = below ? box.lower[at] : box.upper[at];
    if (!bounded(held))
    {
        return base;
    }
    const Real bound = below ? (std::min)(given.bound, held) : (std::max)(given.bound, held);
    return {.variable = base.variable, .sign = base.sign, .bound = bound};
}

std::vector<Allowance> allowances(std::span<const Pair> pairs,
                                  std::span<const Band> own,
                                  const Tolerances &tolerances)
{
    std::vector<Allowance> allowed;
    allowed.reserve(pairs.size());
    for (const auto &[p, q] : pairs)
    {
        allowed.push_back({.p = tolerances.allowance(p.bound, own[to_size(p.variable)]),
                           .q = tolerances.allowance(q.bound, own[to_size(q.variable)])});
    }
    return allowed;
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

Real gap_of(std::span<const Pair> pairs, std::span<const Real> x) noexcept
{
    Real gap = 0.0;
    for (const auto &[p, q] : pairs)
    {
        gap += value_of(p, x) * value_of(q, x);
    }
    return gap;
}

bool open_at(const Pair &pair, const Allowance &allowed, std::span<const Real> x) noexcept
{
    return value_of(pair.p, x) > allowed.p && value_of(pair.q, x) > allowed.q;
}

void describe(Event &event, Real penalty)
{
    event.module = "ipm";
    event.text = "pair penalty raised";
    event.fields = {{"penalty", text_of(penalty)}};
}

}

Real Dynamic::penalty() const noexcept
{
    return penalty_;
}

bool Dynamic::weak(const Pair &pair,
                   const Standing &standing,
                   std::span<const Real> x) const noexcept
{
    const Real p = value_of(pair.p, x);
    const Real q = value_of(pair.q, x);
    const Real bar = penalty_ * p * q / kExcess;
    return standing.mu < bar && slope_of(pair.p, standing.slopes) * p < bar &&
           slope_of(pair.q, standing.slopes) * q < bar;
}

bool Dynamic::raise(const Gap &gap, const Standing &standing) noexcept
{
    if (standing.restored)
    {
        recent_ = kUnseen;
    }
    const bool stalled = gap.total > kDecrease * (std::max)(recent_[0], recent_[1]);
    const bool wanted = gap.weak || (standing.refused && gap.open);
    recent_ = {recent_[1], gap.total};
    if (!stalled || !wanted || penalty_ >= kCap)
    {
        return false;
    }
    recent_ = kUnseen;
    penalty_ = (std::min)(kFactor * penalty_, kCap);
    return true;
}

class Penalized final : public Problem
{
  public:
    Penalized(Problem &inner,
              std::span<const Pair> pairs,
              const Tolerances &tolerances,
              Timing timing);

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
    bool weighted() const override;
    bool reweight(const Standing &standing, std::span<const Real> x) override;
    void follow(const Bounds &box) noexcept override;
    std::vector<Extent> extents(const Bounds &box) const override;
    std::optional<Real> restoration_scale(std::span<const Real> jacobian) const override;
    bool linear() const override;
    bool affine() const override;

  private:
    Real charge(std::span<const Real> x) const noexcept;
    Gap measured(const Standing &standing, std::span<const Real> x) const;

    Problem &inner_;
    Timing timing_;
    std::vector<Pair> given_;
    std::vector<Pair> base_;
    std::vector<Pair> pairs_;
    std::vector<Allowance> allowed_;
    Overlay overlay_;
    std::vector<Real> bare_;
    Dynamic rule_;
};

Penalized::Penalized(Problem &inner,
                     std::span<const Pair> pairs,
                     const Tolerances &tolerances,
                     Timing timing)
    : inner_(inner), timing_(timing), given_(pairs.begin(), pairs.end()),
      base_(relaxed_pairs(pairs, inner.variable_bounds().own, tolerances)), pairs_(base_),
      allowed_(allowances(pairs, inner.variable_bounds().own, tolerances)),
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
    const Real penalty = rule_.penalty();
    for (const auto &[p, q] : pairs_)
    {
        g[to_size(p.variable)] += penalty * p.sign * value_of(q, x);
        g[to_size(q.variable)] += penalty * q.sign * value_of(p, x);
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
        values[to_size(overlay_.cross[k])] += weight * rule_.penalty() * curvature;
    }
}

bool Penalized::weighted() const
{
    return true;
}

bool Penalized::reweight(const Standing &standing, std::span<const Real> x)
{
    const bool changed = inner_.reweight(standing, x);
    if (!rule_.raise(measured(standing, x), standing))
    {
        return changed;
    }
    const auto fill = [&](Event &event) { describe(event, rule_.penalty()); };
    timing_.stream.emit(EventKind::Message, EventLevel::Debug, fill);
    return true;
}

void Penalized::follow(const Bounds &box) noexcept
{
    for (std::size_t k = 0; k < pairs_.size(); ++k)
    {
        pairs_[k] = {.p = followed(given_[k].p, base_[k].p, box),
                     .q = followed(given_[k].q, base_[k].q, box)};
    }
}

std::vector<Extent> Penalized::extents(const Bounds &box) const
{
    return inner_.extents(box);
}

std::optional<Real> Penalized::restoration_scale(std::span<const Real> jacobian) const
{
    return inner_.restoration_scale(jacobian);
}

bool Penalized::linear() const
{
    return pairs_.empty() && inner_.linear();
}

bool Penalized::affine() const
{
    return inner_.affine();
}

Real Penalized::charge(std::span<const Real> x) const noexcept
{
    return rule_.penalty() * gap_of(pairs_, x);
}

Gap Penalized::measured(const Standing &standing, std::span<const Real> x) const
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "pairs");
    Gap gap{.total = gap_of(pairs_, x)};
    for (std::size_t k = 0; k < pairs_.size(); ++k)
    {
        if (open_at(base_[k], allowed_[k], x))
        {
            gap.open = true;
            gap.weak = gap.weak || rule_.weak(pairs_[k], standing, x);
        }
    }
    return gap;
}

Penalty::Penalty() = default;

Penalty::~Penalty() = default;

Problem &Penalty::do_prepare(Problem &inner,
                             std::span<const Pair> pairs,
                             const Tolerances &tolerances,
                             Timing timing)
{
    problem_ = std::make_unique<Penalized>(inner, pairs, tolerances, timing);
    return *problem_;
}

}
