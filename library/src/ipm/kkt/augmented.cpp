#include "ipm/kkt/augmented.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/newton/entries.hpp"
#include "ipm/newton/refiner.hpp"
#include "ipm/newton/scaling.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm
{

using linalg::Symmetric;
using newton::diagonal_entries;
using newton::Entries;
using newton::hessian_entries;
using newton::jacobian_entries;
using newton::member_entries;
using newton::pattern_of;
using newton::slots_of;

namespace
{

std::vector<std::int8_t> signs_of(Counts counts)
{
    std::vector<std::int8_t> signs(to_size(counts.variables + counts.slacks), 1);
    signs.resize(signs.size() + to_size(counts.rows), -1);
    return signs;
}

}

Augmented::Augmented(std::unique_ptr<linalg::Refining> refining,
                     linalg::Refining::Settings settings)
    : refiner_(std::move(refining), settings)
{
}

linalg::Inertia Augmented::do_prepare(const Form &form,
                                      const Blocks &blocks,
                                      linalg::LinearSolver &solver,
                                      Timing timing)
{
    counts_ = form.counts();
    const Index primal = counts_.variables + counts_.slacks;
    const Index size = primal + counts_.rows;
    const Entries scaling = scaling_.prepare(blocks);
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
    projection_ = linalg::Block(size, 1);
    lifted_.assign(to_size(size), 0.0);
    refiner_.prepare(size, scaling_);
    solver.analyse(pattern_, {.signs = signs_}, timing);
    return {.positive = primal, .negative = counts_.rows, .zero = 0};
}

std::span<const Real> Augmented::do_assemble(const Iterate &iterate,
                                             const Values &values,
                                             std::span<const Real> hessian,
                                             Delta delta,
                                             Delta kept)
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
    scaling_.scale(iterate);
    scaling_.add(slots_.scaling, values_);
    std::ranges::copy(values_, factored_.begin());
    shift(factored_, delta);
    shift(values_, kept);
    return factored_;
}

void Augmented::shift(std::span<Real> matrix, Delta delta) const
{
    const std::size_t primal = to_size(counts_.variables + counts_.slacks);
    for (std::size_t k = 0; k < slots_.diagonal.size(); ++k)
    {
        matrix[to_size(slots_.diagonal[k])] += k < primal ? delta.w : -delta.c;
    }
}

std::optional<linalg::Refinement> Augmented::do_solve(const Residuals &residuals,
                                                      Real mu,
                                                      linalg::LinearSolver &solver,
                                                      Iterate &direction,
                                                      Timing timing)
{
    const Symmetric matrix(pattern_, values_);
    const linalg::Inverse inverse(solver);
    return refiner_.solve(residuals, mu, linalg::Operator(matrix), inverse, direction, timing);
}

std::optional<linalg::Refinement> Augmented::do_refine(const Residuals &residuals,
                                                       Real mu,
                                                       linalg::LinearSolver &solver,
                                                       Iterate &direction,
                                                       Timing timing)
{
    const Symmetric matrix(pattern_, values_);
    const linalg::Inverse inverse(solver);
    return refiner_.refine(residuals, mu, linalg::Operator(matrix), inverse, direction, timing);
}

void Augmented::do_project(linalg::LinearSolver &solver, Iterate &direction, Timing timing)
{
    const std::size_t primal = to_size(counts_.variables + counts_.slacks);
    const std::span<Real> solution = projection_.column(0);
    std::ranges::copy(direction.lambda, std::span(lifted_).subspan(primal).begin());
    Symmetric(pattern_, values_).apply(lifted_, solution);
    std::ranges::fill(solution.subspan(primal), 0.0);
    linalg::Inverse(solver).solve(projection_, timing);
    std::ranges::copy(solution.subspan(primal), direction.lambda.begin());
}

}
