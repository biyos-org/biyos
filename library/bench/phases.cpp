#include "phases.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "systems.hpp"
#include "utils/timing.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <string_view>
#include <vector>

namespace biyos::bench
{

namespace
{

constexpr Real kAccurate = 1e-8;

struct Times
{
    double analyse;
    double factor;
    double refactor;
};

struct Solved
{
    double seconds;
    Real backward;
};

struct Run
{
    Times times;
    linalg::Report report;
    std::optional<Solved> solved;
};

class Phase
{
  public:
    explicit Phase(Env &env) : timing_{.stream = env.stream(), .tree = tree_} {}

    Timing timing() const noexcept { return timing_; }
    double seconds() const { return seconds_of(tree_); }

  private:
    TimingTree tree_;
    Timing timing_;
};

std::string_view claim_name(linalg::Report::Claim claim)
{
    switch (claim)
    {
    case linalg::Report::Claim::Exact:
        return "exact";
    case linalg::Report::Claim::Perturbed:
        return "perturbed";
    case linalg::Report::Claim::None:
        return "none";
    }
    return "";
}

std::vector<Real> right_side(const linalg::Symmetric &product, Index size)
{
    const std::vector<Real> ones(to_size(size), 1.0);
    std::vector<Real> b(to_size(size));
    product.apply(ones, b);
    return b;
}

Real backward_of(const linalg::Symmetric &product, std::span<const Real> b, std::span<const Real> x)
{
    const linalg::Operator a(product);
    linalg::Residual residual(static_cast<Index>(b.size()));
    residual.weigh(a);
    return residual.measure(a, b, x).worst();
}

Solved solve_ones(Env &env, linalg::LinearSolver &solver, const linalg::Matrix &matrix)
{
    const Index size = matrix.pattern().size();
    const linalg::Symmetric product(matrix);
    const std::vector<Real> b = right_side(product, size);
    linalg::Block x(size, 1);
    std::ranges::copy(b, x.values().begin());
    Phase solve(env);
    solver.solve(linalg::Part::All, x, solve.timing());
    return {.seconds = solve.seconds(), .backward = backward_of(product, b, x.values())};
}

Run run_solver(Env &env, const linalg::Matrix &matrix)
{
    const Lookup lookup(env.options());
    const std::unique_ptr<linalg::LinearSolver> solver =
        env.registry().select<linalg::LinearSolver>(lookup);
    Phase analyse(env);
    solver->analyse(matrix.pattern(), {}, analyse.timing());
    Phase factor(env);
    solver->factor(matrix.values(), factor.timing());
    Phase refactor(env);
    const linalg::Report report = solver->factor(matrix.values(), refactor.timing());
    Run run{.times = {.analyse = analyse.seconds(),
                      .factor = factor.seconds(),
                      .refactor = refactor.seconds()},
            .report = report,
            .solved = std::nullopt};
    if (run.report.inertia.zero == 0)
    {
        run.solved = solve_ones(env, *solver, matrix);
    }
    return run;
}

void print(const Run &run, std::ostream &out)
{
    const linalg::Report &report = run.report;
    out << "analyse " << run.times.analyse << '\n';
    out << "factor " << run.times.factor << '\n';
    out << "refactor " << run.times.refactor << '\n';
    out << "entries " << report.statistics.entries << '\n';
    out << "stored " << report.statistics.stored << '\n';
    out << "flops " << report.statistics.flops << '\n';
    out << "front " << report.statistics.front << '\n';
    out << "supernodes " << report.statistics.supernodes << '\n';
    out << "positive " << report.inertia.positive << '\n';
    out << "negative " << report.inertia.negative << '\n';
    out << "zero " << report.inertia.zero << '\n';
    out << "delayed " << report.delayed << '\n';
    out << "perturbed " << report.perturbed << '\n';
    out << "claim " << claim_name(report.claim) << '\n';
    if (run.solved)
    {
        out << "solve " << run.solved->seconds << '\n';
        out << "backward " << run.solved->backward << '\n';
    }
}

}

int time_phases(Env &env, const System &system, std::ostream &out)
{
    out << "size " << system.matrix.pattern().size() << '\n';
    out << "nonzeros " << system.matrix.pattern().entries() << '\n';
    const Run run = run_solver(env, system.matrix);
    print(run, out);
    if (system.inertia && *system.inertia != run.report.inertia)
    {
        out << "inertia " << run.report.inertia.positive << ' ' << run.report.inertia.negative
            << ' ' << run.report.inertia.zero << " against " << system.inertia->positive << ' '
            << system.inertia->negative << ' ' << system.inertia->zero << '\n';
        return kMismatch;
    }
    if (!run.solved)
    {
        out << "singular with " << run.report.inertia.zero << " zero pivots\n";
        return kSingular;
    }
    if (!(run.solved->backward <= kAccurate))
    {
        out << "backward " << run.solved->backward << " above " << kAccurate << '\n';
        return kInaccurate;
    }
    return kSolved;
}

}
