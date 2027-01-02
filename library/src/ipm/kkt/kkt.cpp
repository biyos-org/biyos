#include "ipm/kkt/kkt.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/newton/leeway.hpp"
#include "ipm/utils/prepared.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"

#include <algorithm>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace biyos::ipm
{

Kkt::Kkt(Tolerances tolerances) noexcept : tolerances_(tolerances) {}

void Kkt::prepare(const Form &form,
                  const Blocks &blocks,
                  linalg::LinearSolver &solver,
                  Timing timing,
                  const Deadline *deadline)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "prepare");
    solver_ = &solver;
    deadline_ = deadline;
    leeway_.emplace(form, blocks, tolerances_);
    expected_ = do_prepare(form, blocks, solver, timing);
    stage_ = Stage::Prepared;
}

bool Kkt::assemble(const Iterate &iterate,
                   const Values &values,
                   std::span<const Real> hessian,
                   Delta delta,
                   Delta kept,
                   Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "assemble");
    check_prepared(solver_ != nullptr, "kkt", "assemble");
    retained_ = kept;
    settling_ = delta.c > 0.0;
    if (settling_)
    {
        leeway_->measure(values, iterate);
        kept = {.w = delta.w, .c = 0.0};
    }
    matrix_ = do_assemble(iterate, values, hessian, delta, kept);
    newton_ = {.delta = delta, .inertia = {}, .refinement = {}};
    tell(kept);
    bare_ = settling_ && delta.w > 0.0 && convex();
    if (bare_)
    {
        aim({});
    }
    stage_ = all_finite(matrix_) ? Stage::Assembled : Stage::Prepared;
    return stage_ == Stage::Assembled;
}

const linalg::Report &Kkt::factor(Timing timing)
{
    require(Stage::Assembled, "factor", "a finite assemble");
    const linalg::Report &report = do_factor(*solver_, matrix_, timing, deadline_);
    newton_.inertia = report.inertia;
    stage_ = Stage::Factored;
    return report;
}

Newton Kkt::solve(const Residuals &residuals, Real mu, Iterate &direction, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "solve");
    require(Stage::Factored, "solve", "factor");
    do
    {
        newton_.refinement =
            do_solve(residuals, leeway(residuals), mu, *solver_, direction, timing);
    } while (withdraws());
    record(newton_.refinement);
    return newton_;
}

Newton Kkt::refine(const Residuals &residuals, Real mu, Iterate &direction, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "refine");
    require(Stage::Factored, "refine", "factor");
    do
    {
        newton_.refinement =
            do_refine(residuals, leeway(residuals), mu, *solver_, direction, timing);
    } while (withdraws());
    record(newton_.refinement);
    return newton_;
}

void Kkt::invert(Iterate &direction, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "invert");
    require(Stage::Factored, "invert", "factor");
    solver_->remember();
    solver_->aim(linalg::Target::Other);
    do_invert(*solver_, direction, timing);
    solver_->aim(target_);
    solver_->recall();
}

void Kkt::require(Stage stage, std::string_view operation, std::string_view after) const
{
    check_prepared(solver_ != nullptr, "kkt", operation);
    if (stage_ != stage)
    {
        throw Error(ErrorKind::Internal,
                    "kkt",
                    std::string(operation) + " before " + std::string(after));
    }
}

const Leeway::Grant *Kkt::leeway(const Residuals &residuals) noexcept
{
    return settling_ ? &leeway_->grant(residuals) : nullptr;
}

bool Kkt::withdraws()
{
    const std::optional<linalg::Refinement> &refinement = newton_.refinement;
    if (!settling_ || !refinement || refinement->outcome != linalg::Refinement::Outcome::Refused)
    {
        return false;
    }
    if (bare_)
    {
        bare_ = false;
        aim({.w = newton_.delta.w, .c = 0.0});
        return true;
    }
    settling_ = false;
    aim(retained_);
    return true;
}

void Kkt::aim(Delta kept)
{
    do_aim(kept);
    tell(kept);
}

void Kkt::tell(Delta kept) noexcept
{
    const Delta &delta = newton_.delta;
    const bool same = identical(kept.w, delta.w) && identical(kept.c, delta.c);
    target_ = same ? linalg::Target::Factored : linalg::Target::Other;
    solver_->aim(target_);
}

void Kkt::record(const std::optional<linalg::Refinement> &refinement) noexcept
{
    if (!refinement)
    {
        return;
    }
    const bool converged = refinement->outcome == linalg::Refinement::Outcome::Converged;
    accuracy_.backward = (std::max)(accuracy_.backward, refinement->backward.worst());
    accuracy_.inexact = accuracy_.inexact || !converged;
}

Accuracy Kkt::take_accuracy() noexcept
{
    return std::exchange(accuracy_, {});
}

void Kkt::remember() noexcept
{
    former_ = accuracy_;
    solver_->remember();
}

void Kkt::recall() noexcept
{
    accuracy_ = former_;
    solver_->recall();
}

linalg::Inertia Kkt::expected() const noexcept
{
    return expected_;
}

bool Kkt::definite() const noexcept
{
    return false;
}

bool Kkt::convex() const noexcept
{
    return false;
}

const linalg::Report &Kkt::do_factor(linalg::LinearSolver &solver,
                                     std::span<const Real> matrix,
                                     Timing timing,
                                     const Deadline *deadline)
{
    return solver.factor(matrix, timing, deadline);
}

}
