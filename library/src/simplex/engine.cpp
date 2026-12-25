#include "simplex/engine.hpp"

#include "core/numeric/tolerances.hpp"
#include "core/stopping/stopping.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/dual/loop.hpp"
#include "simplex/dual/rows.hpp"
#include "simplex/dual/sides.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/dual/values.hpp"
#include "simplex/form/scale.hpp"
#include "simplex/pricing/pricing.hpp"
#include "simplex/ratio/ratio.hpp"
#include "simplex/run.hpp"

#include <cstddef>
#include <numeric>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::simplex
{

namespace
{

using basis::Status;
using dual::Box;
using dual::box_of;
using dual::End;
using dual::Loop;
using dual::Roles;
using dual::Rule;
using dual::Seating;
using dual::Stage;
using dual::stage_of;

constexpr std::size_t kSpans = 16;

Roles roles_of(const Registry &registry, const Lookup &lookup)
{
    return {.pricing = registry.make<Pricing>("dse", lookup),
            .ratio = registry.make<Ratio>("flip", lookup)};
}

std::optional<Ending> ending_of(End end) noexcept
{
    switch (end)
    {
    case End::Solved:
        return Ending::Optimal;
    case End::Blocked:
        return Ending::Infeasible;
    case End::Lost:
        return std::nullopt;
    case End::Stopped:
        return Ending::Stopped;
    case End::Unsure:
    case End::Trouble:
        return Ending::Undecided;
    }
    return Ending::Undecided;
}

Infeasibility primal_of(const Form &form, std::span<const Real> x)
{
    Infeasibility primal;
    std::vector<Real> excesses(x.size());
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        excesses[j] = dual::excess_of(form.bounds, to_index(j), x[j]);
        primal.count += excesses[j] > 0.0 ? 1 : 0;
    }
    unscale_primal(form, excesses);
    primal.sum = std::accumulate(excesses.begin(), excesses.end(), 0.0);
    return primal;
}

Real wrong_of(const Form &form, const Basis &basis, std::vector<Real> d)
{
    unscale_dual(form, d);
    Real sum = 0.0;
    for (std::size_t j = 0; j < d.size(); ++j)
    {
        const Status side = basis.statuses()[j];
        const Kind kind = dual::held(kind_of(form.bounds.lower[j], form.bounds.upper[j]), side);
        sum += side == Status::Basic ? 0.0 : dual::violation(kind, d[j]);
    }
    return sum;
}

class Engine
{
  public:
    Engine(Run &run, Roles roles)
        : run_(run), stage_(stage_of(run.form)), loop_(run, std::move(roles))
    {
    }

    Outcome solve();

  private:
    Ending ending();
    std::optional<Ending> restarted(Rule rule);
    End opening(Rule rule);
    End closing(Rule rule);
    bool within(Real wrong) const noexcept;

    Run &run_;
    Stage stage_;
    Loop loop_;
    std::optional<Box> box_;
};

Outcome Engine::solve()
{
    Ending found = ending();
    const std::span<const Real> shifts = loop_.values().shifts();
    std::vector<Real> kept(shifts.begin(), shifts.end());
    const bool closed = loop_.close(stage_, Seating::Keep);
    Point point = closed ? loop_.values().state().point() : Point{};
    const Infeasibility primal = closed ? primal_of(run_.form, point.x) : Infeasibility{};
    Infeasibility dual = loop_.values().dual();
    dual.sum = closed ? wrong_of(run_.form, run_.basis, point.d) : 0.0;
    if (found == Ending::Optimal && !closed)
    {
        found = Ending::Undecided;
    }
    else if (found == Ending::Optimal && !(dual.count == 0 && within(dual.sum)))
    {
        found = Ending::Feasible;
    }
    const std::span<const Real> ray = loop_.ray();
    run_.record.refactors = run_.factor.tally().refactors;
    run_.record.nonzeros = run_.factor.tally().nonzeros;
    return {.ending = found,
            .status = loop_.status(),
            .basis = std::move(run_.basis),
            .point = std::move(point),
            .primal = primal,
            .dual = dual,
            .shifts = std::move(kept),
            .ray = found == Ending::Infeasible ? std::vector<Real>(ray.begin(), ray.end())
                                               : std::vector<Real>(),
            .record = run_.record};
}

Ending Engine::ending()
{
    const std::optional<Ending> first = ending_of(closing(Rule::Growing));
    if (first)
    {
        return *first;
    }
    if (run_.record.iterations == 0)
    {
        const std::optional<Ending> second = restarted(Rule::Growing);
        if (second)
        {
            return *second;
        }
    }
    return restarted(Rule::Least).value_or(Ending::Undecided);
}

std::optional<Ending> Engine::restarted(Rule rule)
{
    const Offset shifts = run_.record.shifts;
    const End end = opening(rule);
    if (end != End::Solved && end != End::Unsure)
    {
        return ending_of(end);
    }
    const bool receding = loop_.recedes();
    if (!loop_.close(stage_, Seating::Sign))
    {
        return Ending::Undecided;
    }
    if (loop_.values().dual().count == 0)
    {
        return ending_of(closing(rule));
    }
    if (run_.record.shifts > shifts)
    {
        return std::nullopt;
    }
    if (receding)
    {
        return Ending::DualInfeasible;
    }
    return ending_of(loop_.status() == TerminationStatus::NotSolved ? End::Unsure : End::Stopped);
}

End Engine::opening(Rule rule)
{
    const Timer timer(run_.timing.stream, run_.timing.tree, "simplex", "phase1");
    if (!box_)
    {
        box_ = box_of(run_.form, run_.tolerances);
    }
    return loop_.run(stage_of(*box_), rule);
}

End Engine::closing(Rule rule)
{
    const Timer timer(run_.timing.stream, run_.timing.tree, "simplex", "phase2");
    return loop_.run(stage_, rule);
}

bool Engine::within(Real wrong) const noexcept
{
    const Real objective = loop_.values().state().objective(stage_).value;
    const Real scale = Tolerances::scale_of(objective);
    return wrong <= stopping::threshold_of(scale, run_.tolerances.gap());
}

}

Outcome solve(const Form &form,
              Basis basis,
              const Registry &registry,
              const Lookup &lookup,
              const Deadline &deadline,
              Timing timing,
              Settings settings)
{
    timing.tree.reserve(timing.tree.nodes().size() + kSpans);
    const Tolerances tolerances(lookup);
    Run run{.form = form,
            .tolerances = tolerances,
            .deadline = deadline,
            .timing = timing,
            .limit = settings.iterations,
            .basis = std::move(basis),
            .factor = Factor(form.columns, tolerances, settings.threshold),
            .record = {}};
    return Engine(run, roles_of(registry, lookup)).solve();
}

}
