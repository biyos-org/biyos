#include "ipm/kkt/normal.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/options/options.hpp"
#include "core/options/text.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/newton/border.hpp"
#include "ipm/newton/constraints.hpp"
#include "ipm/newton/entries.hpp"
#include "ipm/newton/refiner.hpp"
#include "ipm/newton/scaling.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos::ipm
{

using newton::Entries;
using newton::Entry;

namespace
{

class System
{
  public:
    System(std::span<const Real> diagonal,
           const newton::Constraints &constraints,
           Delta kept) noexcept
        : diagonal_(diagonal), constraints_(constraints), kept_(kept)
    {
    }

    void apply(std::span<const Real> x, std::span<Real> y) const
    {
        const std::size_t primal = diagonal_.size();
        constraints_.product(x.first(primal), y.subspan(primal));
        constraints_.transposed(x.subspan(primal), y.first(primal));
        for (std::size_t i = 0; i < primal; ++i)
        {
            y[i] += (diagonal_[i] + kept_.w) * x[i];
        }
        for (std::size_t i = primal; i < x.size(); ++i)
        {
            y[i] -= kept_.c * x[i];
        }
    }

    void apply_abs(std::span<const Real> x, std::span<Real> y) const
    {
        const std::size_t primal = diagonal_.size();
        constraints_.product_abs(x.first(primal), y.subspan(primal));
        constraints_.transposed_abs(x.subspan(primal), y.first(primal));
        for (std::size_t i = 0; i < primal; ++i)
        {
            y[i] += std::abs(diagonal_[i] + kept_.w) * x[i];
        }
        for (std::size_t i = primal; i < x.size(); ++i)
        {
            y[i] += std::abs(kept_.c) * x[i];
        }
    }

  private:
    std::span<const Real> diagonal_;
    const newton::Constraints &constraints_;
    Delta kept_;
};

[[noreturn]] void refuse_normal(const std::string &reason)
{
    throw Error(ErrorKind::Unsupported, subject(name_of(Option::IpmKkt)), "normal needs " + reason);
}

std::vector<Offset> diagonal_slots(const Entries &entries, const std::string &reason)
{
    std::vector<Offset> slots;
    slots.reserve(entries.size());
    for (const Entry &entry : entries)
    {
        if (entry.row != entry.column)
        {
            refuse_normal(reason);
        }
        slots.push_back(entry.column);
    }
    return slots;
}

Entries product_entries(const linalg::Columns &jacobian, std::span<const Index> columns)
{
    Entries entries;
    for (const Index j : columns)
    {
        const std::span<const Index> rows = jacobian.column(j);
        for (std::size_t a = 0; a < rows.size(); ++a)
        {
            for (std::size_t b = 0; b <= a; ++b)
            {
                entries.push_back(newton::lower(rows[a], rows[b]));
            }
        }
    }
    return entries;
}

Entries slack_entries(std::span<const Index> members)
{
    Entries entries;
    for (const Index row : members)
    {
        entries.push_back({.row = row, .column = row});
    }
    return entries;
}

linalg::Report failed()
{
    return {.inertia = {.positive = 0, .negative = 1, .zero = 0},
            .perturbed = 0,
            .delayed = 0,
            .rank = 0,
            .zeros = {},
            .statistics = {},
            .claim = linalg::Report::Claim::None};
}

}

Normal::Normal(std::unique_ptr<linalg::Refining> refining,
               linalg::Refining::Settings settings,
               std::optional<Index> threshold)
    : refiner_(std::move(refining), settings), failed_(failed()), threshold_(threshold)
{
}

bool Normal::definite() const noexcept
{
    return true;
}

linalg::Inertia Normal::do_prepare(const Form &form,
                                   const Blocks &blocks,
                                   linalg::LinearSolver &solver,
                                   Timing timing)
{
    const Counts counts = form.counts();
    const Index primal = counts.variables + counts.slacks;
    hessian_ =
        diagonal_slots(newton::hessian_entries(form.hessian_pattern()), "a diagonal Hessian");
    scaled_ = diagonal_slots(scaling_.prepare(blocks), "a diagonal cone scaling");
    constraints_.prepare(form);
    diagonal_.assign(to_size(primal), 0.0);
    pivots_.assign(diagonal_.size(), 0.0);
    scratch_.assign(diagonal_.size(), 0.0);
    refiner_.prepare(primal + counts.rows, scaling_);
    analyse(form, solver, timing);
    reduced_ = linalg::Block(pattern_.size(), 1);
    return {.positive = counts.rows, .negative = border_.width(), .zero = 0};
}

void Normal::analyse(const Form &form, linalg::LinearSolver &solver, Timing timing)
{
    const Index rows = form.counts().rows;
    const linalg::Columns &jacobian = constraints_.jacobian();
    const Entries border = border_.prepare(jacobian, threshold_);
    const Entries products = product_entries(jacobian, border_.sparse());
    const Entries slacks = slack_entries(constraints_.members());
    const Entries shifts = newton::diagonal_entries(rows);
    const Index size = rows + border_.width();
    pattern_ = newton::pattern_of(size, {products, slacks, shifts, border});
    products_ = newton::slots_of(pattern_, products);
    slacks_ = newton::slots_of(pattern_, slacks);
    shifts_ = newton::slots_of(pattern_, shifts);
    bordered_ = newton::slots_of(pattern_, border);
    signs_.assign(to_size(rows), 1);
    signs_.resize(to_size(size), -1);
    negatives_ = solver.capabilities().inertia ? border_.width() : 0;
    values_.assign(to_size(pattern_.entries()), 0.0);
    inner_ = &solver;
    solver.analyse(pattern_, {.signs = signs_}, timing);
}

std::span<const Real> Normal::do_assemble(const Iterate &iterate,
                                          const Values &values,
                                          std::span<const Real> hessian,
                                          Delta delta,
                                          Delta kept)
{
    kept_ = kept;
    load(iterate, values, hessian);
    if (!all_finite(diagonal_))
    {
        return diagonal_;
    }
    if (!all_finite(constraints_.values()))
    {
        return constraints_.values();
    }
    usable_ = pivot(delta.w);
    if (usable_)
    {
        reduce(delta);
        usable_ = all_finite(values_);
    }
    return usable_ ? std::span<const Real>(values_) : std::span<const Real>();
}

void Normal::load(const Iterate &iterate, const Values &values, std::span<const Real> hessian)
{
    std::ranges::fill(diagonal_, 0.0);
    for (std::size_t k = 0; k < hessian.size(); ++k)
    {
        diagonal_[to_size(hessian_[k])] += hessian[k];
    }
    scaling_.scale(iterate);
    scaling_.add(scaled_, diagonal_);
    constraints_.load(values.jacobian);
}

bool Normal::pivot(Real w)
{
    std::ranges::transform(diagonal_, pivots_.begin(), [w](Real d) { return d + w; });
    return all_finite(pivots_) && std::ranges::all_of(pivots_, [](Real p) { return p > 0.0; });
}

void Normal::reduce(Delta delta)
{
    std::ranges::fill(values_, 0.0);
    add_products();
    add_slacks();
    add_shifts(delta.c);
    border_.add(bordered_, constraints_, pivots_, values_);
}

void Normal::add_products()
{
    const linalg::Columns &jacobian = constraints_.jacobian();
    const std::span<const Real> values = constraints_.values();
    std::size_t at = 0;
    for (const Index j : border_.sparse())
    {
        const std::span<const Real> column =
            values.subspan(to_size(jacobian.starts()[to_size(j)]), jacobian.column(j).size());
        const Real pivot = pivots_[to_size(j)];
        for (std::size_t a = 0; a < column.size(); ++a)
        {
            for (std::size_t b = 0; b <= a; ++b)
            {
                values_[to_size(products_[at++])] += column[a] * column[b] / pivot;
            }
        }
    }
}

void Normal::add_slacks()
{
    const std::size_t variables = to_size(constraints_.jacobian().width());
    for (std::size_t k = 0; k < slacks_.size(); ++k)
    {
        values_[to_size(slacks_[k])] += 1.0 / pivots_[variables + k];
    }
}

void Normal::add_shifts(Real c)
{
    for (const Offset slot : shifts_)
    {
        values_[to_size(slot)] += c;
    }
}

const linalg::Report &Normal::do_factor(linalg::LinearSolver &solver,
                                        std::span<const Real> matrix,
                                        Timing timing)
{
    if (!usable_)
    {
        return failed_;
    }
    const linalg::Report &report = solver.factor(matrix, timing);
    return report.inertia.negative == negatives_ ? report : failed_;
}

std::optional<linalg::Refinement> Normal::do_solve(const Residuals &residuals,
                                                   Real mu,
                                                   linalg::LinearSolver &,
                                                   Iterate &direction,
                                                   Timing timing)
{
    const System system(diagonal_, constraints_, kept_);
    const linalg::Inverse inverse(eliminated_);
    return refiner_.solve(residuals, mu, linalg::Operator(system), inverse, direction, timing);
}

std::optional<linalg::Refinement> Normal::do_refine(const Residuals &residuals,
                                                    Real mu,
                                                    linalg::LinearSolver &,
                                                    Iterate &direction,
                                                    Timing timing)
{
    const System system(diagonal_, constraints_, kept_);
    const linalg::Inverse inverse(eliminated_);
    return refiner_.refine(residuals, mu, linalg::Operator(system), inverse, direction, timing);
}

void Normal::eliminate(std::span<Real> y, Timing timing)
{
    const std::span<Real> xs = y.first(pivots_.size());
    const std::span<Real> lambda = y.subspan(pivots_.size());
    const std::span<Real> reduced = reduced_.column(0);
    const std::span<Real> r = reduced.first(lambda.size());
    std::ranges::transform(xs, pivots_, scratch_.begin(), std::divides<>());
    constraints_.product(scratch_, r);
    std::ranges::transform(r, lambda, r.begin(), std::minus<>());
    std::ranges::fill(reduced.subspan(lambda.size()), 0.0);
    inner_->solve(linalg::Part::All, reduced_, timing);
    std::ranges::copy(r, lambda.begin());
    constraints_.transposed(lambda, scratch_);
    for (std::size_t i = 0; i < xs.size(); ++i)
    {
        xs[i] = (xs[i] - scratch_[i]) / pivots_[i];
    }
}

Normal::Eliminated::Eliminated(Normal &normal) noexcept : normal_(normal) {}

void Normal::Eliminated::solve(linalg::Block &block, Timing timing)
{
    for (Index j = 0; j < block.columns(); ++j)
    {
        normal_.eliminate(block.column(j), timing);
    }
}

}
