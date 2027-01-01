#include "ipm/kkt/augmented.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/newton/entries.hpp"
#include "ipm/newton/leeway.hpp"
#include "ipm/newton/refiner.hpp"
#include "ipm/newton/scaling.hpp"
#include "ipm/newton/systems.hpp"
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
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm
{

using linalg::Symmetric;
using newton::augmented_system;
using newton::AugmentedSystem;
using newton::slots_of;

Augmented::Augmented(std::unique_ptr<linalg::Refining> refining,
                     linalg::Refining::Settings settings,
                     Tolerances tolerances)
    : Kkt(tolerances), refiner_(std::move(refining), settings)
{
}

linalg::Inertia Augmented::do_prepare(const Form &form,
                                      const Blocks &blocks,
                                      linalg::LinearSolver &solver,
                                      Timing timing)
{
    counts_ = form.counts();
    const Index primal = counts_.variables + counts_.slacks;
    build_system(form, blocks);
    values_.assign(to_size(pattern_.entries()), 0.0);
    unshifted_.assign(slots_.diagonal.size(), 0.0);
    refiner_.prepare(pattern_.size(), scaling_);
    slacks_.prepare(form, pattern_);
    right_ = linalg::Block(pattern_.size(), 1);
    solver.analyse(pattern_, {.signs = signs_, .refined = refiner_.refines()}, timing);
    return {.positive = primal, .negative = counts_.rows, .zero = 0};
}

void Augmented::build_system(const Form &form, const Blocks &blocks)
{
    AugmentedSystem system = augmented_system(form, scaling_.prepare(blocks));
    slots_ = {.hessian = slots_of(system.pattern, system.hessian),
              .jacobian = slots_of(system.pattern, system.jacobian),
              .members = slots_of(system.pattern, system.members),
              .scaling = slots_of(system.pattern, system.scaling),
              .diagonal = slots_of(system.pattern, system.diagonal)};
    pattern_ = std::move(system.pattern);
    signs_ = std::move(system.signs);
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
    for (std::size_t k = 0; k < slots_.diagonal.size(); ++k)
    {
        unshifted_[k] = values_[to_size(slots_.diagonal[k])];
    }
    kept_ = kept;
    shift(values_, delta);
    return values_;
}

const linalg::Report &Augmented::do_factor(linalg::LinearSolver &solver,
                                           std::span<const Real> matrix,
                                           Timing timing,
                                           const Deadline *deadline)
{
    slacks_.load(matrix);
    const linalg::Report &report = solver.factor(matrix, timing, deadline);
    unchanged_ = report.claim != linalg::Report::Claim::None && report.perturbed == 0;
    do_aim(kept_);
    return report;
}

void Augmented::do_aim(Delta kept)
{
    for (std::size_t k = 0; k < slots_.diagonal.size(); ++k)
    {
        values_[to_size(slots_.diagonal[k])] = unshifted_[k];
    }
    shift(values_, kept);
    refiner_.forget();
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
                                                      const Leeway::Grant *leeway,
                                                      Real mu,
                                                      linalg::LinearSolver &solver,
                                                      Iterate &direction,
                                                      Timing timing)
{
    const Symmetric matrix(pattern_, values_);
    Recovered recovered(*this, solver);
    const linalg::Inverse inverse(recovered);
    return refiner_
        .solve(residuals, leeway, mu, linalg::Operator(matrix), inverse, direction, timing);
}

std::optional<linalg::Refinement> Augmented::do_refine(const Residuals &residuals,
                                                       const Leeway::Grant *leeway,
                                                       Real mu,
                                                       linalg::LinearSolver &solver,
                                                       Iterate &direction,
                                                       Timing timing)
{
    const Symmetric matrix(pattern_, values_);
    Recovered recovered(*this, solver);
    const linalg::Inverse inverse(recovered);
    return refiner_
        .refine(residuals, leeway, mu, linalg::Operator(matrix), inverse, direction, timing);
}

void Augmented::do_invert(linalg::LinearSolver &solver, Iterate &direction, Timing timing)
{
    Recovered recovered(*this, solver);
    refiner_.invert(linalg::Inverse(recovered), direction, timing);
}

Augmented::Recovered::Recovered(Augmented &augmented, linalg::LinearSolver &solver) noexcept
    : augmented_(augmented), solver_(solver)
{
}

void Augmented::Recovered::solve(linalg::Block &block, Timing timing)
{
    augmented_.right_ = block;
    solver_.solve(linalg::Part::All, block, timing);
    if (!augmented_.unchanged_)
    {
        return;
    }
    for (Index j = 0; j < block.columns(); ++j)
    {
        augmented_.slacks_.recover(augmented_.right_.column(j), block.column(j));
    }
}

}
