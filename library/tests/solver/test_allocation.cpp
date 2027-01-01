#include "adapted.hpp"
#include "allocations.hpp"
#include "bound.hpp"
#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "edges.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/solve.hpp"
#include "lines.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "presolve/engine.hpp"
#include "solver/bricks.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Session;
using biyos::Stopping;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::test::adapted;
using biyos::test::allocations;
using biyos::test::at_edge;
using biyos::test::held;
using biyos::test::watch;

constexpr Index kDense = 100;
constexpr std::size_t kHeld = 5;

biyos::Hook held_at_analyse(std::optional<std::size_t> &count)
{
    return [&count](const Event &event)
    {
        if (!count && at_edge(event, "linalg", "analyse", "begin"))
        {
            count = held();
        }
    };
}

struct Endless
{
    Stopping preset;
    std::vector<Option> solve;
    std::vector<Option> recheck;
};

const Endless kRefused{.preset = Stopping::Kkt,
                       .solve = {},
                       .recheck = {Option::ComplAbs, Option::ComplRel}};
const Endless kOpen{.preset = Stopping::Auto, .solve = {Option::GapRel}, .recheck = {}};

void set_zero(Options &options, const std::vector<Option> &tolerances)
{
    for (const Option tolerance : tolerances)
    {
        options.set_double(tolerance, 0.0);
    }
}

std::size_t refereed_allocations(const Endless &endless, int limit)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    Options options(env);
    options.set_int(Option::IterationLimit, limit);
    set_zero(options, endless.solve);
    const Lookup lookup(options);
    Options exact(env);
    set_zero(exact, endless.recheck);
    const Lookup strict(exact);
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    const biyos::Model model = biyos::test::quadratic(biyos::ObjectiveSense::Minimize);
    biyos::Evaluation evaluation(model, env.stream(), env.pool());
    biyos::solver::nlp::Problem problem = adapted(model, evaluation, lookup);
    const biyos::presolve::Engine engine(env.registry(), lookup, {});
    const biyos::presolve::Reduction reduction = biyos::test::reduction_of(model);
    biyos::solver::nlp::Presolved presolved(problem, reduction, engine);
    biyos::ipm::Form form = biyos::ipm::Form::build(presolved, lookup, timing);
    const biyos::Deadline deadline(lookup, env.clock(), env.interrupt());
    biyos::solver::nlp::Policies policies{
        .accept = biyos::stopping::Policy(env.registry(), strict, Stopping::Kkt),
        .final = biyos::stopping::Policy(env.registry(), strict, Stopping::Kkt)};
    const biyos::solver::nlp::Postsolve postsolve{.presolved = presolved,
                                                  .reduction = reduction,
                                                  .engine = engine};
    biyos::solver::nlp::Referee referee(form,
                                        postsolve,
                                        problem,
                                        biyos::test::rechecked(model, problem, evaluation, lookup),
                                        lookup,
                                        policies,
                                        timing);
    const std::vector<Real> start(4, 0.0);
    const std::size_t before = allocations();
    const biyos::ipm::Outcome outcome = biyos::ipm::solve(form,
                                                          {.start = start},
                                                          env.registry(),
                                                          lookup,
                                                          endless.preset,
                                                          deadline,
                                                          timing,
                                                          &referee);
    const std::size_t after = allocations();
    EXPECT_EQ(outcome.iterations, Index{limit});
    return after - before;
}

}

TEST(AllocationTest, Doubt)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    const Lookup lookup(env.options());
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    const biyos::Model model = biyos::test::tied(biyos::kInfinity);
    biyos::Evaluation evaluation(model, env.stream(), env.pool());
    biyos::solver::nlp::Problem problem = adapted(model, evaluation, lookup);
    biyos::solver::nlp::Recheck recheck =
        biyos::test::rechecked(model, problem, evaluation, lookup);
    biyos::stopping::Policy policy(env.registry(), lookup, Stopping::Kkt);
    const biyos::solver::Point clear{.x = {1.0, 3.0}, .rows = {0.0}, .bounds = {0.0, 0.0}};
    const biyos::solver::Point doubtful{.x = {1e16, 1e16 + 2.0},
                                        .rows = {1.0},
                                        .bounds = {0.0, 0.0}};
    recheck.verify(clear, biyos::stopping::Misses::Counted, policy, timing);
    const std::size_t first = allocations();
    recheck.verify(doubtful, biyos::stopping::Misses::Counted, policy, timing);
    EXPECT_TRUE(recheck.distant());
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Recheck)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    const Lookup lookup(env.options());
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    const biyos::Model model = biyos::test::quadratic(biyos::ObjectiveSense::Minimize);
    biyos::Evaluation evaluation(model, env.stream(), env.pool());
    biyos::solver::nlp::Problem problem = adapted(model, evaluation, lookup);
    const biyos::presolve::Engine engine(env.registry(), lookup, {});
    const biyos::presolve::Reduction reduction = biyos::test::reduction_of(model);
    biyos::solver::nlp::Presolved presolved(problem, reduction, engine);
    biyos::ipm::Form form = biyos::ipm::Form::build(presolved, lookup, timing);
    const biyos::Deadline deadline(lookup, env.clock(), env.interrupt());
    const std::vector<Real> start(4, 0.0);
    const biyos::ipm::Outcome outcome = biyos::ipm::solve(form,
                                                          {.start = start},
                                                          env.registry(),
                                                          lookup,
                                                          Stopping::Kkt,
                                                          deadline,
                                                          timing,
                                                          nullptr);
    biyos::solver::nlp::Expansion expansion(form, presolved);
    biyos::solver::nlp::Recheck recheck =
        biyos::test::rechecked(model, problem, evaluation, lookup);
    biyos::stopping::Policy policy(env.registry(), lookup, Stopping::Kkt);
    recheck.verify(expansion.point_of(outcome.iterate),
                   biyos::stopping::Misses::Counted,
                   policy,
                   timing);
    const std::size_t first = allocations();
    recheck.verify(expansion.point_of(outcome.iterate),
                   biyos::stopping::Misses::Counted,
                   policy,
                   timing);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Measure)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    const Lookup lookup(env.options());
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    const biyos::Model model = biyos::test::paired({});
    biyos::Evaluation evaluation(model, env.stream(), env.pool());
    biyos::solver::nlp::Problem problem = adapted(model, evaluation, lookup);
    biyos::solver::nlp::Recheck recheck =
        biyos::test::rechecked(model, problem, evaluation, lookup);
    biyos::stopping::Policy policy(env.registry(),
                                   lookup,
                                   biyos::stopping::final_slots_of(Stopping::Kkt));
    const biyos::solver::Point point{.x = {2.0, 0.0, 2.0, 0.0},
                                     .rows = {0.0, 1.0},
                                     .bounds = {0.0, 0.0, 0.0, 0.0}};
    recheck.verify(point, biyos::stopping::Misses::Counted, policy, timing);
    const std::size_t first = allocations();
    recheck.verify(point, biyos::stopping::Misses::Counted, policy, timing);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Plain)
{
    Env env;
    const Lookup lookup(env.options());
    biyos::Model model = biyos::test::paired({});
    model.delete_complements(std::array<Index, 1>{0});
    biyos::Evaluation evaluation(model, env.stream(), env.pool());
    const std::vector<Real> start = biyos::solver::nlp::starts_of(model, biyos::Family::Variable);
    const biyos::solver::mpcc::Lift lift =
        biyos::solver::mpcc::lift(model, evaluation, lookup, start);
    const std::size_t first = allocations();
    const biyos::solver::mpcc::Measure measure(model, evaluation, lookup, lift);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Referee)
{
    EXPECT_EQ(refereed_allocations(kRefused, 6), refereed_allocations(kRefused, 9));
}

TEST(AllocationTest, Held)
{
    EXPECT_EQ(refereed_allocations(kOpen, 7), refereed_allocations(kOpen, 9));
}

TEST(AllocationTest, Bound)
{
    biyos::test::Harness harness(biyos::test::exponential(), biyos::solver::nlp::Region::Exact);
    biyos::solver::nlp::Bound bound = harness.bound(harness.proved());
    const std::vector<Real> x(to_size(harness.model.n_variables()), 1.0);
    const std::vector<Real> rows(to_size(harness.model.n_constraints()), -1.0);
    const biyos::solver::nlp::Bound::Node node = harness.node(x, rows);
    static_cast<void>(bound.estimate(node, harness.timing));
    static_cast<void>(bound.refutation(node, harness.timing));
    const std::size_t first = allocations();
    static_cast<void>(bound.estimate(node, harness.timing));
    static_cast<void>(bound.refutation(node, harness.timing));
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, HessianCopies)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    Session session(env);
    session.change() = biyos::test::dense(kDense);
    const std::size_t entries = to_size(kDense) * to_size(kDense + 1) / 2;
    watch(entries * sizeof(Index));
    session.evaluation();
    const std::size_t evaluator = held();
    std::optional<std::size_t> analysed;
    session.add_hook(EventKind::Span, EventLevel::Info, held_at_analyse(analysed));
    biyos::solver::solve(session);
    watch(0);
    ASSERT_TRUE(analysed);
    EXPECT_EQ(*analysed - evaluator, kHeld);
}
