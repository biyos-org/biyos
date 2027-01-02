#include "ipm/restore/feasibility.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/slices.hpp"
#include "ipm/restore/restore.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm
{

namespace
{

linalg::Columns widened(const linalg::Columns &columns)
{
    const Index height = columns.height();
    std::vector<Offset> starts(columns.starts().begin(), columns.starts().end());
    std::vector<Index> rows(columns.rows().begin(), columns.rows().end());
    for (Index k = 0; k < 2 * height; ++k)
    {
        rows.push_back(k % height);
        starts.push_back(starts.back() + 1);
    }
    return {height, std::move(starts), std::move(rows)};
}

linalg::Pattern extended(const linalg::Pattern &pattern, Index extra)
{
    std::vector<Offset> starts(pattern.starts().begin(), pattern.starts().end());
    std::vector<Index> rows(pattern.rows().begin(), pattern.rows().end());
    for (Index k = 0; k < extra; ++k)
    {
        rows.push_back(pattern.size() + k);
        starts.push_back(starts.back() + 1);
    }
    return {pattern.size() + extra, std::move(starts), std::move(rows)};
}

Records records_of(const Form &form)
{
    const Records &original = form.original().variables;
    Records records;
    for (const Index j : form.layout().variables.members)
    {
        const std::size_t at = to_size(j);
        records.box.lower.push_back(original.box.lower[at]);
        records.box.upper.push_back(original.box.upper[at]);
        records.own.push_back(original.own[at]);
        records.extents.push_back(original.extents[at]);
    }
    const std::size_t elastic = 2 * form.original().rows.own.size();
    records.box.lower.insert(records.box.lower.end(), elastic, 0.0);
    records.box.upper.insert(records.box.upper.end(), elastic, kInfinity);
    records.own.insert(records.own.end(), elastic, kExactBand);
    records.extents.insert(records.extents.end(), elastic, Extent{});
    return records;
}

Member member_of(const Form &form, const Selection &selection, std::size_t m)
{
    const Index column = selection.columns[m];
    const Index variables = form.counts().variables;
    const bool variable = column < variables;
    const std::vector<Index> &rows = form.layout().rows.members;
    return {.carrier = variable ? Carrier::Variable : Carrier::Row,
            .index = variable ? column : rows[to_size(column - variables)],
            .sign = selection.signs[m],
            .offset = selection.offsets[m]};
}

std::vector<Conic> cones_of(const Form &form)
{
    std::vector<Conic> cones;
    for (const Slice &slice : form.slices())
    {
        Conic cone{.kind = slice.kind, .parameters = slice.parameters, .members = {}};
        for (std::size_t m = 0; m < slice.selection.columns.size(); ++m)
        {
            cone.members.push_back(member_of(form, slice.selection, m));
        }
        cones.push_back(std::move(cone));
    }
    return cones;
}

struct Split
{
    Real p = 0.0;
    Real n = 0.0;
};

Split split(Real residual, Real mu) noexcept
{
    const Real scaled = Feasibility::kPenalty * residual;
    const Real root = std::hypot(mu, scaled);
    const Real twice = 2.0 * Feasibility::kPenalty;
    const Real n =
        scaled <= mu ? (mu - scaled + root) / twice : residual * mu / (root + scaled - mu);
    const Real p =
        scaled >= -mu ? (mu + scaled + root) / twice : -residual * mu / (root - scaled - mu);
    return {.p = p, .n = n};
}

Real pushed_low(Real lower) noexcept
{
    return bounded(lower) ? lower + Tolerances::bound_move(lower) : lower;
}

Real pushed_high(Real upper) noexcept
{
    return bounded(upper) ? upper - Tolerances::bound_move(upper) : upper;
}

void push(std::span<const Real> from, const Box &box, std::span<Real> to) noexcept
{
    for (std::size_t j = 0; j < from.size(); ++j)
    {
        const Real low = pushed_low(box.lower[j]);
        const Real high = pushed_high(box.upper[j]);
        to[j] = (std::max)(low, (std::min)(from[j], high));
    }
}

void follow(std::span<const Real> rows,
            const Subset &subset,
            const Box &box,
            std::span<Real> s) noexcept
{
    for (std::size_t k = 0; k < s.size(); ++k)
    {
        const Real row = rows[to_size(subset.members[k])];
        const bool inside = pushed_low(box.lower[k]) < row && row < pushed_high(box.upper[k]);
        if (inside)
        {
            s[k] = row;
        }
    }
}

void capped(std::span<const Real> from, std::span<Real> to) noexcept
{
    for (std::size_t k = 0; k < from.size(); ++k)
    {
        to[k] = (std::min)(Feasibility::kPenalty, from[k]);
    }
}

}

class Elastic final : public Problem
{
  public:
    explicit Elastic(Form &form);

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
    bool reweight(const Standing &standing, std::span<const Real>) override;
    std::vector<Extent> extents(const Bounds &) const override;
    std::optional<Real> restoration_scale(std::span<const Real> jacobian) const override;
    bool affine() const override;
    std::span<const Conic> cones() const override;

    Form &form() noexcept;
    void start(std::span<const Real> x, Real mu) noexcept;
    void recentre(std::span<const Real> x, Real excess) noexcept;

  private:
    void relax(std::span<const Real> x, std::span<Real> values) const noexcept;
    void center(std::span<const Real> x) noexcept;

    Form &form_;
    std::size_t count_;
    std::size_t height_;
    std::size_t entries_;
    Records variables_;
    linalg::Columns jacobian_;
    linalg::Pattern hessian_;
    std::vector<Conic> cones_;
    std::vector<Real> reference_;
    std::vector<Real> scale_;
    Real zeta_ = 0.0;
    Real ceiling_ = kInfinity;
    bool moved_ = false;
};

Elastic::Elastic(Form &form)
    : form_(form), count_(to_size(form.counts().variables)), height_(to_size(form.counts().rows)),
      entries_(to_size(form.jacobian_pattern().entries())), variables_(records_of(form)),
      jacobian_(widened(form.jacobian_pattern())),
      hessian_(extended(form.hessian_pattern(), to_index(2 * height_))), cones_(cones_of(form)),
      reference_(count_), scale_(count_)
{
}

Shape Elastic::shape() const
{
    return {.variables = to_index(count_ + 2 * height_), .rows = to_index(height_)};
}

Bounds Elastic::variable_bounds() const
{
    return {variables_.box.lower, variables_.box.upper, variables_.own};
}

Bounds Elastic::row_bounds() const
{
    const Records &rows = form_.original().rows;
    return {rows.box.lower, rows.box.upper, rows.own};
}

MultiplierStarts Elastic::multiplier_starts() const
{
    return {};
}

const linalg::Columns &Elastic::jacobian_pattern() const
{
    return jacobian_;
}

const linalg::Pattern &Elastic::hessian_pattern() const
{
    return hessian_;
}

Real Elastic::objective(std::span<const Real> x)
{
    Real proximity = 0.0;
    for (std::size_t j = 0; j < count_; ++j)
    {
        const Real gap = x[j] - reference_[j];
        proximity += scale_[j] * gap * gap;
    }
    const std::span<const Real> elastic = x.subspan(count_);
    const Real total = std::accumulate(elastic.begin(), elastic.end(), 0.0);
    return Feasibility::kPenalty * total + 0.5 * zeta_ * proximity;
}

void Elastic::gradient(std::span<const Real> x, std::span<Real> g)
{
    for (std::size_t j = 0; j < count_; ++j)
    {
        g[j] = zeta_ * scale_[j] * (x[j] - reference_[j]);
    }
    std::ranges::fill(g.subspan(count_), Feasibility::kPenalty);
}

void Elastic::rows(std::span<const Real> x, std::span<Real> values)
{
    form_.rows_at(x.first(count_), values);
    relax(x, values);
}

Real Elastic::trial(std::span<const Real> x, std::span<Real> values)
{
    const Real outer = form_.trial_at(x.first(count_), values);
    relax(x, values);
    return std::isfinite(outer) ? objective(x) : outer;
}

void Elastic::relax(std::span<const Real> x, std::span<Real> values) const noexcept
{
    for (std::size_t i = 0; i < height_; ++i)
    {
        values[i] += x[count_ + height_ + i] - x[count_ + i];
    }
}

void Elastic::jacobian(std::span<const Real> x, std::span<Real> values)
{
    form_.jacobian_at(x.first(count_), values.first(entries_));
    std::ranges::fill(values.subspan(entries_, height_), -1.0);
    std::ranges::fill(values.subspan(entries_ + height_), 1.0);
}

void Elastic::hessian(std::span<const Real> x,
                      Real weight,
                      std::span<const Real> weights,
                      std::span<Real> values)
{
    const std::size_t outer = to_size(form_.hessian_pattern().entries());
    form_.hessian_at(x.first(count_), 0.0, weights, values.first(outer));
    const std::span<const Offset> starts = hessian_.starts();
    for (std::size_t j = 0; j < count_; ++j)
    {
        values[to_size(starts[j])] += weight * zeta_ * scale_[j];
    }
    std::ranges::fill(values.subspan(outer), 0.0);
}

bool Elastic::weighted() const
{
    return true;
}

bool Elastic::reweight(const Standing &standing, std::span<const Real>)
{
    const Real zeta = (std::min)(ceiling_, std::sqrt(standing.mu));
    const bool changed = !identical(std::exchange(zeta_, zeta), zeta);
    return std::exchange(moved_, false) || changed;
}

std::vector<Extent> Elastic::extents(const Bounds &) const
{
    return variables_.extents;
}

std::optional<Real> Elastic::restoration_scale(std::span<const Real> jacobian) const
{
    return Feasibility::kPenalty * linalg::infinity_norm(jacobian.first(entries_));
}

bool Elastic::affine() const
{
    return form_.affine();
}

std::span<const Conic> Elastic::cones() const
{
    return cones_;
}

Form &Elastic::form() noexcept
{
    return form_;
}

void Elastic::start(std::span<const Real> x, Real mu) noexcept
{
    center(x);
    zeta_ = std::sqrt(mu);
    ceiling_ = kInfinity;
    moved_ = false;
}

void Elastic::recentre(std::span<const Real> x, Real excess) noexcept
{
    center(x);
    ceiling_ = (std::max)(0.0, excess) / (2.0 * static_cast<Real>(count_));
    moved_ = true;
}

void Elastic::center(std::span<const Real> x) noexcept
{
    for (std::size_t j = 0; j < count_; ++j)
    {
        const Real damping = 1.0 / Tolerances::scale_of(x[j]);
        reference_[j] = x[j];
        scale_[j] = damping * damping;
    }
}

Feasibility::Feasibility() = default;

Feasibility::~Feasibility() = default;

Problem *Feasibility::do_prepare(Form &form, Timing)
{
    elastic_ = std::make_unique<Elastic>(form);
    rows_.assign(to_size(form.counts().rows), 0.0);
    return elastic_.get();
}

Real Feasibility::do_start(const Entry &entry, Iterate &inner)
{
    const Real mu = (std::max)(entry.mu, linalg::infinity_norm(entry.residual));
    const Form &form = elastic_->form();
    const std::size_t count = entry.point.x.size();
    const std::size_t height = entry.residual.size();
    const std::size_t lower = form.finite().x.lower.size();
    const std::span<const Real> w = entry.point.w;
    const std::span<Real> x = inner.x;
    const std::span<Real> z = inner.w;
    elastic_->start(entry.point.x, mu);
    push(entry.point.x, form.relaxed().x, x.first(count));
    push(entry.point.s, form.relaxed().s, inner.s);
    std::ranges::fill(inner.lambda, 0.0);
    capped(w.first(lower), z.first(lower));
    capped(w.subspan(lower), z.subspan(lower + 2 * height));
    for (std::size_t i = 0; i < height; ++i)
    {
        const Split parts = split(entry.residual[i], mu);
        x[count + i] = parts.p;
        x[count + height + i] = parts.n;
        z[lower + i] = mu / parts.p;
        z[lower + height + i] = mu / parts.n;
    }
    return mu;
}

void Feasibility::do_recover(const Iterate &inner,
                             std::span<Real> x,
                             std::span<Real> s,
                             Timing timing)
{
    std::ranges::copy(std::span(inner.x).first(x.size()), x.begin());
    std::ranges::copy(inner.s, s.begin());
    Form &form = elastic_->form();
    form.rows(x, rows_, timing);
    follow(rows_, form.layout().rows, form.relaxed().s, s);
}

void Feasibility::do_multipliers(const Iterate &inner, Iterate &outer)
{
    const std::size_t lower = elastic_->form().finite().x.lower.size();
    const std::size_t elastic = 2 * inner.lambda.size();
    const std::span<const Real> z = inner.w;
    const std::span<Real> w = outer.w;
    std::ranges::copy(inner.lambda, outer.lambda.begin());
    std::ranges::copy(z.first(lower), w.begin());
    std::ranges::copy(z.subspan(lower + elastic), w.subspan(lower).begin());
}

void Feasibility::do_recentre(const Iterate &inner, Real excess)
{
    elastic_->recentre(inner.x, excess);
}

}
