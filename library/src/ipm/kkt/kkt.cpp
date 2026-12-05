#include "ipm/kkt/kkt.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"

#include <span>
#include <string>
#include <string_view>

namespace biyos::ipm
{

namespace
{

void check_prepared(const linalg::LinearSolver *solver, std::string_view call)
{
    if (solver == nullptr)
    {
        throw Error(ErrorKind::InvalidArgument, "kkt", std::string(call) + " before prepare");
    }
}

}

void Kkt::prepare(const Form &form,
                  const Blocks &blocks,
                  linalg::LinearSolver &solver,
                  Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "prepare");
    solver_ = &solver;
    expected_ = do_prepare(form, blocks, solver, timing);
}

const linalg::Report &Kkt::assemble(const Iterate &iterate,
                                    const Values &values,
                                    std::span<const Real> hessian,
                                    Real mu,
                                    Delta delta,
                                    Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "assemble");
    check_prepared(solver_, "assemble");
    const linalg::Report &report =
        solver_->factor(do_assemble(iterate, values, hessian, mu, delta), timing);
    newton_ = {.delta = delta, .inertia = report.inertia, .refinement = {}};
    return report;
}

Newton Kkt::solve(const Residuals &residuals, Iterate &direction, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "solve");
    check_prepared(solver_, "solve");
    newton_.refinement = do_solve(residuals, *solver_, direction, timing);
    return newton_;
}

linalg::Inertia Kkt::expected() const noexcept
{
    return expected_;
}

}
