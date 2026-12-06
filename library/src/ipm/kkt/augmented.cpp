#include "ipm/kkt/augmented.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm
{

using linalg::Pattern;
using linalg::Symmetric;

namespace
{

struct Entry
{
    Index row;
    Index column;
};

using Entries = std::vector<Entry>;

Entry lower(Index i, Index j) noexcept
{
    return {.row = (std::max)(i, j), .column = (std::min)(i, j)};
}

Entries hessian_entries(const Pattern &hessian)
{
    Entries entries;
    for (Index j = 0; j < hessian.size(); ++j)
    {
        for (const Index i : hessian.column(j))
        {
            entries.push_back({.row = i, .column = j});
        }
    }
    return entries;
}

Entries jacobian_entries(const linalg::Columns &jacobian, Index shift)
{
    Entries entries;
    for (Index j = 0; j < jacobian.width(); ++j)
    {
        for (const Index i : jacobian.column(j))
        {
            entries.push_back({.row = shift + i, .column = j});
        }
    }
    return entries;
}

Entries member_entries(std::span<const Index> members, Index columns, Index shift)
{
    Entries entries;
    for (std::size_t k = 0; k < members.size(); ++k)
    {
        entries.push_back({.row = shift + members[k], .column = columns + to_index(k)});
    }
    return entries;
}

Entries diagonal_entries(Index size)
{
    Entries entries;
    for (Index k = 0; k < size; ++k)
    {
        entries.push_back({.row = k, .column = k});
    }
    return entries;
}

Real weight_of(const Selection &selection, Index a, Index b) noexcept
{
    const std::size_t i = to_size(a);
    const std::size_t j = to_size(b);
    const bool folded = a != b && selection.columns[i] == selection.columns[j];
    return selection.signs[i] * selection.signs[j] * (folded ? 2.0 : 1.0);
}

void add_block(const Block &block, Entries &entries, std::vector<Real> &weights)
{
    const Selection &selection = block.selection();
    const Pattern &pattern = block.pattern();
    for (Index b = 0; b < pattern.size(); ++b)
    {
        for (const Index a : pattern.column(b))
        {
            entries.push_back(lower(selection.columns[to_size(a)], selection.columns[to_size(b)]));
            weights.push_back(weight_of(selection, a, b));
        }
    }
}

Pattern pattern_of(Index size, std::initializer_list<std::reference_wrapper<const Entries>> groups)
{
    std::vector<std::vector<Index>> columns(to_size(size));
    for (const Entries &group : groups)
    {
        for (const Entry &entry : group)
        {
            columns[to_size(entry.column)].push_back(entry.row);
        }
    }
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    for (std::vector<Index> &column : columns)
    {
        std::ranges::sort(column);
        const auto [last, end] = std::ranges::unique(column);
        rows.insert(rows.end(), column.begin(), last);
        starts.push_back(to_offset(rows.size()));
    }
    return {size, std::move(starts), std::move(rows)};
}

std::vector<Offset> slots_of(const Pattern &pattern, const Entries &entries)
{
    std::vector<Offset> slots;
    slots.reserve(entries.size());
    for (const Entry &entry : entries)
    {
        const std::span<const Index> rows = pattern.column(entry.column);
        const auto at = std::ranges::lower_bound(rows, entry.row);
        slots.push_back(pattern.starts()[to_size(entry.column)] + (at - rows.begin()));
    }
    return slots;
}

std::span<Real> part(const Blocks &blocks, std::vector<Real> &all, Index k) noexcept
{
    return blocks.slice(std::span<Real>(all), k);
}

std::vector<std::int8_t> signs_of(Counts counts)
{
    std::vector<std::int8_t> signs(to_size(counts.variables + counts.slacks), 1);
    signs.resize(signs.size() + to_size(counts.rows), -1);
    return signs;
}

}

Augmented::Augmented(std::unique_ptr<linalg::Refining> refining,
                     linalg::Refining::Settings settings)
    : refining_(std::move(refining)), settings_(settings)
{
}

linalg::Inertia Augmented::do_prepare(const Form &form,
                                      const Blocks &blocks,
                                      linalg::LinearSolver &solver,
                                      Timing timing)
{
    blocks_ = &blocks;
    counts_ = form.counts();
    const Index primal = counts_.variables + counts_.slacks;
    const Index size = primal + counts_.rows;
    Entries scaling;
    weights_.clear();
    sigma_starts_.assign(1, 0);
    for (Index k = 0; k < blocks.count(); ++k)
    {
        add_block(blocks.block(k), scaling, weights_);
        sigma_starts_.push_back(to_index(scaling.size()));
    }
    const Entries hessian = hessian_entries(form.hessian_pattern());
    const Entries jacobian = jacobian_entries(form.jacobian_pattern(), primal);
    const Entries members = member_entries(form.layout().rows.members, counts_.variables, primal);
    const Entries diagonal = diagonal_entries(size);
    pattern_ = pattern_of(size, {hessian, jacobian, members, scaling, diagonal});
    slots_ = {.hessian = slots_of(pattern_, hessian),
              .jacobian = slots_of(pattern_, jacobian),
              .members = slots_of(pattern_, members),
              .scaling = slots_of(pattern_, scaling),
              .diagonal = slots_of(pattern_, diagonal)};
    signs_ = signs_of(counts_);
    values_.assign(to_size(pattern_.entries()), 0.0);
    factored_.assign(values_.size(), 0.0);
    sigma_.assign(to_size(sigma_starts_.back()), 0.0);
    u_.assign(to_size(blocks.size()), 0.0);
    w_.assign(u_.size(), 0.0);
    right_.assign(u_.size(), 0.0);
    du_.assign(u_.size(), 0.0);
    rhs_ = linalg::Block(size, 1);
    solution_ = linalg::Block(size, 1);
    refining_->prepare(size, 1);
    solver.analyse(pattern_, {.signs = signs_}, timing);
    return {.positive = primal, .negative = counts_.rows, .zero = 0};
}

std::span<Real> Augmented::sigma(Index block) noexcept
{
    return slice_of(std::span<Real>(sigma_), sigma_starts_, block);
}

void Augmented::scale(const Iterate &iterate)
{
    blocks_->select(iterate.x, iterate.s, u_);
    std::ranges::copy(iterate.w, w_.begin());
    for (Index k = 0; k < blocks_->count(); ++k)
    {
        blocks_->block(k).scale(part(*blocks_, u_, k), part(*blocks_, w_, k), sigma(k));
    }
}

std::span<const Real> Augmented::do_assemble(const Iterate &iterate,
                                             const Values &values,
                                             std::span<const Real> hessian,
                                             Delta delta)
{
    std::ranges::fill(values_, 0.0);
    for (std::size_t k = 0; k < hessian.size(); ++k)
    {
        values_[to_size(slots_.hessian[k])] += hessian[k];
    }
    for (std::size_t k = 0; k < values.jacobian.size(); ++k)
    {
        values_[to_size(slots_.jacobian[k])] -= values.jacobian[k];
    }
    for (const Offset slot : slots_.members)
    {
        values_[to_size(slot)] += 1.0;
    }
    scale(iterate);
    for (std::size_t k = 0; k < sigma_.size(); ++k)
    {
        values_[to_size(slots_.scaling[k])] += weights_[k] * sigma_[k];
    }
    std::ranges::copy(values_, factored_.begin());
    const std::size_t primal = to_size(counts_.variables + counts_.slacks);
    for (std::size_t k = 0; k < slots_.diagonal.size(); ++k)
    {
        factored_[to_size(slots_.diagonal[k])] += k < primal ? delta.w : -delta.c;
    }
    return factored_;
}

std::optional<linalg::Refinement> Augmented::do_solve(const Residuals &residuals,
                                                      Real mu,
                                                      linalg::LinearSolver &solver,
                                                      Iterate &direction,
                                                      Timing timing)
{
    fill(residuals, mu);
    if (!all_finite(rhs_.values()))
    {
        return std::nullopt;
    }
    std::ranges::copy(rhs_.values(), solution_.values().begin());
    solver.solve(linalg::Part::All, solution_, timing);
    if (!all_finite(solution_.values()))
    {
        return std::nullopt;
    }
    return refined(solver, direction, timing);
}

std::optional<linalg::Refinement> Augmented::do_refine(const Residuals &residuals,
                                                       Real mu,
                                                       linalg::LinearSolver &solver,
                                                       Iterate &direction,
                                                       Timing timing)
{
    fill(residuals, mu);
    load(direction);
    if (!all_finite(rhs_.values()) || !all_finite(solution_.values()))
    {
        return std::nullopt;
    }
    return refined(solver, direction, timing);
}

linalg::Refinement Augmented::refined(linalg::LinearSolver &solver,
                                      Iterate &direction,
                                      Timing timing)
{
    const Symmetric matrix(pattern_, values_);
    const linalg::Refinement refinement =
        refining_->refine(matrix, solver, rhs_, solution_, settings_, timing).front();
    store(direction);
    recover(direction);
    return refinement;
}

void Augmented::load(const Iterate &direction)
{
    const std::span<Real> y = solution_.column(0);
    const std::size_t n = direction.x.size();
    const std::size_t ns = direction.s.size();
    std::ranges::copy(direction.x, y.begin());
    std::ranges::copy(direction.s, y.subspan(n).begin());
    std::ranges::copy(direction.lambda, y.subspan(n + ns).begin());
}

void Augmented::store(Iterate &direction) const
{
    const std::span<const Real> y = solution_.column(0);
    const std::size_t n = direction.x.size();
    const std::size_t ns = direction.s.size();
    std::ranges::copy(y.first(n), direction.x.begin());
    std::ranges::copy(y.subspan(n, ns), direction.s.begin());
    std::ranges::copy(y.subspan(n + ns), direction.lambda.begin());
}

void Augmented::fill(const Residuals &residuals, Real mu)
{
    for (Index k = 0; k < blocks_->count(); ++k)
    {
        blocks_->block(k).right_side(part(*blocks_, u_, k),
                                     part(*blocks_, w_, k),
                                     mu,
                                     part(*blocks_, right_, k));
    }
    const std::span<Real> b = rhs_.column(0);
    const std::span<Real> bx = b.first(residuals.dual.x.size());
    const std::span<Real> bs = b.subspan(bx.size(), residuals.dual.s.size());
    std::ranges::transform(residuals.dual.x, bx.begin(), std::negate<>());
    std::ranges::transform(residuals.dual.s, bs.begin(), std::negate<>());
    std::ranges::copy(residuals.primal, b.subspan(bx.size() + bs.size()).begin());
    blocks_->subtract_transposed(right_, bx, bs);
}

void Augmented::recover(Iterate &direction)
{
    blocks_->apply(direction.x, direction.s, du_);
    for (Index k = 0; k < blocks_->count(); ++k)
    {
        blocks_->block(k).recover(sigma(k),
                                  part(*blocks_, right_, k),
                                  part(*blocks_, du_, k),
                                  part(*blocks_, direction.w, k));
    }
}

}
