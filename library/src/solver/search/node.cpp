#include "solver/search/node.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/problem.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "relax/convexity.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/result.hpp"
#include "solver/search/boxed.hpp"
#include "solver/search/hull.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"

#include <algorithm>
#include <cstddef>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos::solver::search
{

namespace
{

using tree::Evaluation;
using tree::Outcome;

void fail(const std::string &message)
{
    throw Error(ErrorKind::Internal, std::string(kSolver.text()), message);
}

std::vector<Real> copied(std::span<const Real> values)
{
    return {values.begin(), values.end()};
}

Real side_of(Real node, Real whole, Real user) noexcept
{
    return presolve::kept(node, whole) ? user : node;
}

Evaluation unresolved() noexcept
{
    return {.outcome = Outcome::Unresolved,
            .bound = -kInfinity,
            .proved = false,
            .candidate = std::nullopt};
}

Evaluation infeasible(bool proved) noexcept
{
    return {.outcome = Outcome::Infeasible,
            .bound = kInfinity,
            .proved = proved,
            .candidate = std::nullopt};
}

Evaluation bounded(Real bound, bool proved) noexcept
{
    return {.outcome = Outcome::Bounded,
            .bound = bound,
            .proved = proved,
            .candidate = std::nullopt};
}

bool finite(const Point &point) noexcept
{
    return all_finite(point.x) && all_finite(point.rows);
}

}

ipm::Bounds NodeSolve::Held::view() const noexcept
{
    return {.lower = lower, .upper = upper, .own = own};
}

Proofs proofs_of(const Model &model, const Registry &registry, const Lookup &lookup, Timing timing)
{
    const std::size_t rows = to_size(model.n_constraints());
    try
    {
        const relax::Convexity convexity(model, registry, lookup, timing);
        Proofs proofs{.objective = convexity.objective(), .rows = {}};
        proofs.rows.reserve(rows);
        for (Index i = 0; i < model.n_constraints(); ++i)
        {
            proofs.rows.push_back(convexity.sides(i));
        }
        return proofs;
    }
    catch (const std::bad_alloc &)
    {
        return {.objective = false, .rows = std::vector<relax::Sides>(rows)};
    }
}

NodeSolve::NodeSolve(Root root, Method method, Proofs proofs)
    : root_(root), method_(method), proofs_(std::move(proofs)), tolerances_(method.lookup),
      policies_(nlp::policies_of(method.registry, method.lookup, method.preset, root.lifted)),
      bound_(root.problem,
             root.model,
             method.lookup,
             {.objective = proofs_.objective, .rows = proofs_.rows},
             nlp::Region::Accepted),
      x_(to_size(root.problem.shape().variables))
{
    const ipm::Bounds presolved = root_.postsolve.presolved.variable_bounds();
    const ipm::Bounds user = root_.problem.variable_bounds();
    const std::size_t columns = to_size(root_.model.n_variables());
    whole_ = {.lower = copied(presolved.lower.first(columns)),
              .upper = copied(presolved.upper.first(columns)),
              .own = presolved.own.first(columns)};
    forward_ = {.lower = copied(presolved.lower),
                .upper = copied(presolved.upper),
                .own = presolved.own};
    back_ = {.lower = copied(user.lower), .upper = copied(user.upper), .own = user.own};
    user_ = hull_of(root_.model, back_.view(), tolerances_);
}

const Model &NodeSolve::model() const noexcept
{
    return root_.model;
}

std::optional<tree::Box> NodeSolve::box() const
{
    if (!user_)
    {
        return std::nullopt;
    }
    return root_of(root_.model,
                   *user_,
                   whole_.view(),
                   root_.postsolve.reduction.matrix,
                   tolerances_);
}

NodeResult NodeSolve::solve(const tree::Box &box, const Deadline &deadline, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "node");
    map(box);
    Boxed forward(root_.postsolve.presolved, forward_.view());
    Boxed back(root_.problem, back_.view());
    ipm::Form form = ipm::Form::build(forward, method_.lookup, timing);
    nlp::Referee
        referee(form, root_.postsolve, back, root_.measure, method_.lookup, policies_, timing);
    const ipm::Outcome outcome = ipm::solve(form,
                                            root_.lifted.start,
                                            method_.registry,
                                            method_.lookup,
                                            method_.preset,
                                            deadline,
                                            timing,
                                            &referee);
    const Point &point = referee.recover(outcome.iterate);
    if (!finite(point))
    {
        return {.evaluation = unresolved(),
                .point = std::nullopt,
                .settled = {},
                .iterations = outcome.iterations};
    }
    std::ranges::copy(point.x, x_.begin());
    nlp::clamp_into(back_.view(), x_);
    Evaluation evaluation = judged(point, outcome.report.status, timing);
    if (evaluation.outcome == Outcome::Bounded)
    {
        evaluation.candidate = candidate(referee, point);
    }
    const std::size_t columns = whole_.lower.size();
    const std::size_t accepted = evaluation.candidate ? columns : 0;
    return {.evaluation = evaluation,
            .point = std::span<const Real>(x_).first(columns),
            .settled = std::span<const Real>(settled_.x).first(accepted),
            .iterations = outcome.iterations};
}

void NodeSolve::map(const tree::Box &box)
{
    const std::span<const Real> lower = box.lower();
    const std::span<const Real> upper = box.upper();
    const std::size_t columns = whole_.lower.size();
    if (lower.size() != columns)
    {
        fail("node box of the wrong length");
    }
    if (!user_)
    {
        fail("node box of a model with an empty hull");
    }
    const tree::Box &user = *user_;
    for (std::size_t j = 0; j < columns; ++j)
    {
        if (precedes(upper[j], lower[j]))
        {
            fail("node box with a lower side above its upper side");
        }
        forward_.lower[j] = lower[j];
        forward_.upper[j] = upper[j];
        back_.lower[j] = side_of(lower[j], whole_.lower[j], user.lower()[j]);
        back_.upper[j] = side_of(upper[j], whole_.upper[j], user.upper()[j]);
    }
}

Evaluation NodeSolve::judged(const Point &point, TerminationStatus status, Timing timing)
{
    const nlp::Bound::Node node{.box = back_.view(), .x = point.x, .rows = point.rows};
    if (bound_.infeasible(node, timing))
    {
        return infeasible(true);
    }
    if (status == TerminationStatus::LocallyInfeasible)
    {
        return infeasible(false);
    }
    const nlp::Estimate estimate = bound_.estimate(node, timing);
    if (estimate.proved)
    {
        return bounded(root_.problem.sense() * estimate.value, true);
    }
    return bounded(root_.problem.objective(x_), false);
}

std::optional<tree::Candidate> NodeSolve::candidate(nlp::Referee &referee, const Point &point)
{
    if (!integral(x_))
    {
        return std::nullopt;
    }
    const stopping::Report &report = referee.verify(point);
    if (stopping::check_of(report, stopping::kFeasibility).verdict != stopping::Verdict::Passed)
    {
        return std::nullopt;
    }
    const bool converged = report.claim != Claim::None;
    settled_ = point;
    const Real objective = referee.settle(settled_, report);
    if (!integral(settled_.x))
    {
        return std::nullopt;
    }
    return tree::Candidate{.objective = objective, .converged = converged};
}

bool NodeSolve::integral(std::span<const Real> x) const
{
    const Model &model = root_.model;
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        if (!holds(model.variable(j).kind, x[to_size(j)], tolerances_))
        {
            return false;
        }
    }
    return true;
}

}
