#include "solver/search/node.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "relax/convexity.hpp"
#include "solver/claim.hpp"
#include "solver/judge.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/ranges.hpp"
#include "solver/result.hpp"
#include "solver/root.hpp"
#include "solver/search/boxed.hpp"
#include "solver/search/candidate.hpp"
#include "solver/search/hull.hpp"
#include "solver/search/lattice.hpp"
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

Evaluation reached(Real objective, Real bound) noexcept
{
    return {.outcome = Outcome::Bounded,
            .bound = objective,
            .proved = false,
            .exact = bound,
            .candidate = std::nullopt};
}

bool missed(TerminationStatus status) noexcept
{
    return status == TerminationStatus::Infeasible ||
           status == TerminationStatus::LocallyInfeasible;
}

bool finite(const Point &point) noexcept
{
    return all_finite(point.x) && all_finite(point.rows);
}

nlp::Bound::Node subject_of(const ipm::Bounds &box, const Point &point) noexcept
{
    return {.box = box, .x = point.x, .rows = point.rows};
}

}

ipm::Bounds NodeSolve::Held::view() const noexcept
{
    return {.lower = lower, .upper = upper, .own = own};
}

Proofs proofs_of(const Model &model,
                 const Registry &registry,
                 const Lookup &lookup,
                 Timing timing,
                 const Deadline &deadline)
{
    const std::size_t rows = to_size(model.n_constraints());
    try
    {
        const relax::Convexity convexity(model, registry, lookup, timing, deadline);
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

NodeSolve::NodeSolve(Root root, Method method, Proofs proofs, Timing timing)
    : root_(root), method_(method), proofs_(std::move(proofs)), tolerances_(method.lookup),
      policies_(nlp::policies_of(method.registry, method.lookup, method.preset, root.lifted)),
      bound_(bound_over(nlp::Region::Accepted)), exact_(bound_over(nlp::Region::Exact)),
      lattice_(
          lattice_of(root.model, root.problem.functions().objective, root.problem.sense(), timing)),
      ranges_(root.model), x_(to_size(root.problem.shape().variables))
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

NodeSolve::Run::Run(NodeSolve &solve, Timing timing)
    : forward(solve.root_.postsolve.presolved, solve.forward_.view()),
      back(solve.root_.problem, solve.back_.view()),
      form(ipm::Form::build(forward, solve.method_.lookup, timing)),
      referee(solve.referee_of(form, back, timing))
{
}

NodeSolve::Judge::Judge(NodeSolve &solve, nlp::Referee &referee, Timing timing)
    : solve_(solve), referee_(referee), timing_(timing)
{
}

ipm::Ruling NodeSolve::Judge::judge(const ipm::Iterate &iterate)
{
    return referee_.judge(iterate);
}

bool NodeSolve::Judge::refutes(const ipm::Iterate &iterate)
{
    const Point &point = referee_.witness(iterate);
    const nlp::Bound::Node node = subject_of(solve_.back_.view(), point);
    return solve_.bound_.refutation(node, timing_).has_value();
}

std::optional<Real> NodeSolve::Judge::share(const ipm::Iterate &point)
{
    return referee_.share(point);
}

NodeResult NodeSolve::solve(const tree::Box &box, const Deadline &deadline, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "node");
    const ipm::Outcome outcome = solved(box.lower(), box.upper(), deadline, timing);
    const Point *point = run_->point;
    if (point == nullptr)
    {
        return {.evaluation = unresolved(),
                .point = std::nullopt,
                .objective = kInfinity,
                .converged = false,
                .iterations = outcome.iterations};
    }
    const std::size_t columns = whole_.lower.size();
    const Real objective = root_.problem.objective(x_);
    const bool converged = outcome.report.claim != Claim::None;
    const Real guess = converged ? objective : -kInfinity;
    return {.evaluation = judged(*point, guess, outcome.report.status, timing),
            .point = std::span<const Real>(x_).first(columns),
            .objective = objective,
            .converged = converged,
            .iterations = outcome.iterations};
}

bool NodeSolve::fix(std::span<const Real> lower,
                    std::span<const Real> upper,
                    const Deadline &deadline,
                    Timing timing)
{
    static_cast<void>(solved(lower, upper, deadline, timing));
    return run_->point != nullptr;
}

std::optional<tree::Candidate> NodeSolve::round()
{
    if (!run_ || run_->point == nullptr)
    {
        fail("rounding without a node point");
    }
    settled_ = *run_->point;
    if (!snap(root_.model, tolerances_, back_.view(), settled_.x))
    {
        return std::nullopt;
    }
    return verified(run_->referee, settled_);
}

Real NodeSolve::exact(Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "exact");
    if (vacant(root_.problem, back_.view(), ranges_, tolerances_, timing))
    {
        return kInfinity;
    }
    if (!run_ || run_->point == nullptr)
    {
        return -kInfinity;
    }
    const nlp::Bound::Node node = subject_of(back_.view(), *run_->point);
    if (exact_.refutation(node, timing))
    {
        return kInfinity;
    }
    const nlp::Estimate estimate = exact_.estimate(node, timing);
    return estimate.proved ? raised(estimate) : -kInfinity;
}

const Point &NodeSolve::settled() const noexcept
{
    return settled_;
}

nlp::Bound NodeSolve::bound_over(nlp::Region region)
{
    return nlp::Bound(root_.problem,
                      root_.model,
                      method_.lookup,
                      {.objective = proofs_.objective, .rows = proofs_.rows},
                      region);
}

nlp::Referee NodeSolve::referee_of(const ipm::Form &form, Boxed &back, Timing timing)
{
    return nlp::Referee(form,
                        root_.postsolve,
                        back,
                        recheck_of(root_, back, method_.lookup),
                        method_.lookup,
                        policies_,
                        timing);
}

ipm::Outcome NodeSolve::solved(std::span<const Real> lower,
                               std::span<const Real> upper,
                               const Deadline &deadline,
                               Timing timing)
{
    run_.reset();
    map(lower, upper);
    Run &run = run_.emplace(*this, timing);
    Judge judge(*this, run.referee, timing);
    const Attempt attempt{.form = run.form,
                          .problem = run.back,
                          .referee = run.referee,
                          .exit = judge,
                          .policy = policies_.accept};
    ipm::Outcome outcome = outcome_of(attempt, root_, method_, deadline, timing);
    point_ = run.referee.recover(outcome);
    certify(outcome.report,
            point_,
            root_.model,
            root_.problem,
            back_.view(),
            method_.lookup,
            timing);
    if (finite(point_))
    {
        run.point = &point_;
        std::ranges::copy(point_.x, x_.begin());
        nlp::clamp_into(back_.view(), x_);
    }
    return outcome;
}

Real NodeSolve::sense() const
{
    return root_.problem.sense();
}

void NodeSolve::map(std::span<const Real> lower, std::span<const Real> upper)
{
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
        if (upper[j] < lower[j])
        {
            fail("node box with a lower side above its upper side");
        }
        forward_.lower[j] = lower[j];
        forward_.upper[j] = upper[j];
        back_.lower[j] = side_of(lower[j], whole_.lower[j], user.lower()[j]);
        back_.upper[j] = side_of(upper[j], whole_.upper[j], user.upper()[j]);
    }
}

Evaluation NodeSolve::judged(const Point &point,
                             Real guess,
                             TerminationStatus status,
                             Timing timing)
{
    const nlp::Bound::Node node = subject_of(back_.view(), point);
    if (bound_.refutation(node, timing))
    {
        return infeasible(true);
    }
    if (missed(status))
    {
        return infeasible(false);
    }
    const nlp::Estimate estimate = bound_.estimate(node, timing);
    if (!estimate.proved)
    {
        return bounded(guess, false);
    }
    const Real bound = raised(estimate);
    const bool passed = estimate.dropped.rows > 0 && guess > bound;
    return passed ? reached(guess, bound) : bounded(bound, true);
}

Real NodeSolve::raised(const nlp::Estimate &proved) const
{
    const Real bound = root_.problem.sense() * proved.value;
    return lattice_ ? lattice_->raised(bound) : bound;
}
}
