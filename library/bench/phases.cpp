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
#include "utils/record.hpp"
#include "utils/timing.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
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

Figures times_of(const Run &run)
{
    Figures times{
        {"analyse", run.times.analyse},
        {"factor", run.times.factor},
        {"refactor", run.times.refactor},
    };
    if (run.solved)
    {
        times.emplace_back("solve", run.solved->seconds);
    }
    return times;
}

Figures figures_of(const linalg::Matrix &matrix, const Run &run)
{
    const linalg::Report &report = run.report;
    Figures figures{
        {"size", Offset{matrix.pattern().size()}},
        {"nonzeros", matrix.pattern().entries()},
        {"entries", report.statistics.entries},
        {"stored", report.statistics.stored},
        {"flops", report.statistics.flops},
        {"front", Offset{report.statistics.front}},
        {"supernodes", Offset{report.statistics.supernodes}},
        {"positive", Offset{report.inertia.positive}},
        {"negative", Offset{report.inertia.negative}},
        {"zero", Offset{report.inertia.zero}},
        {"delayed", Offset{report.delayed}},
        {"perturbed", Offset{report.perturbed}},
        {"claim", claim_name(report.claim)},
    };
    if (run.solved)
    {
        figures.emplace_back("backward", run.solved->backward);
    }
    return figures;
}

struct Verdict
{
    Outcome outcome;
    std::string detail;
};

Verdict verdict_of(const System &system, const Run &run)
{
    const linalg::Inertia &found = run.report.inertia;
    std::ostringstream detail;
    if (system.inertia && *system.inertia != found)
    {
        const linalg::Inertia &expected = *system.inertia;
        detail << "inertia " << found.positive << ' ' << found.negative << ' ' << found.zero
               << " against " << expected.positive << ' ' << expected.negative << ' '
               << expected.zero;
        return {.outcome = kMismatch, .detail = detail.str()};
    }
    if (!run.solved)
    {
        detail << "singular with " << found.zero << " zero pivots";
        return {.outcome = kSingular, .detail = detail.str()};
    }
    if (!(run.solved->backward <= kAccurate))
    {
        detail << "backward " << run.solved->backward << " above " << kAccurate;
        return {.outcome = kInaccurate, .detail = detail.str()};
    }
    return {.outcome = kSolved, .detail = {}};
}

}

Record time_phases(Env &env, const System &system)
{
    const Run run = run_solver(env, system.matrix);
    Verdict verdict = verdict_of(system, run);
    return {.outcome = verdict.outcome,
            .times = times_of(run),
            .figures = figures_of(system.matrix, run),
            .detail = std::move(verdict.detail)};
}

}
