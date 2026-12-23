#include "adapted.hpp"
#include "allocations.hpp"
#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "edges.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "lines.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "presolve/engine.hpp"
#include "solver/bricks.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <utility>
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

std::size_t refereed_allocations(int limit)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    Options options(env);
    options.set_int(Option::IterationLimit, limit);
    const Lookup lookup(options);
    Options exact(env);
    exact.set_double(Option::ComplAbs, 0.0);
    exact.set_double(Option::ComplRel, 0.0);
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
    biyos::stopping::Policy policy(env.registry(), strict, Stopping::Kkt);
    const biyos::solver::nlp::Postsolve postsolve{.presolved = presolved,
                                                  .reduction = reduction,
                                                  .engine = engine};
    biyos::solver::nlp::Referee referee(form,
                                        postsolve,
                                        problem,
                                        lookup,
                                        std::move(policy),
                                        timing);
    const std::vector<Real> start(4, 0.0);
    const std::size_t before = allocations();
    const biyos::ipm::Outcome outcome = biyos::ipm::solve(form,
                                                          start,
                                                          env.registry(),
                                                          lookup,
                                                          Stopping::Kkt,
                                                          deadline,
                                                          timing,
                                                          &referee);
    const std::size_t after = allocations();
    EXPECT_EQ(outcome.iterations, Index{limit});
    return after - before;
}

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
    biyos::solver::nlp::Presolved presolved(problem, biyos::test::reduction_of(model), engine);
    biyos::ipm::Form form = biyos::ipm::Form::build(presolved, lookup, timing);
    const biyos::Deadline deadline(lookup, env.clock(), env.interrupt());
    const std::vector<Real> start(4, 0.0);
    const biyos::ipm::Outcome outcome = biyos::ipm::solve(form,
                                                          start,
                                                          env.registry(),
                                                          lookup,
                                                          Stopping::Kkt,
                                                          deadline,
                                                          timing,
                                                          nullptr);
    biyos::solver::nlp::Expansion expansion(form, presolved);
    biyos::solver::nlp::Recheck recheck(problem);
    biyos::stopping::Policy policy(env.registry(), lookup, Stopping::Kkt);
    recheck.verify(expansion.point_of(outcome.iterate), policy, timing);
    const std::size_t first = allocations();
    recheck.verify(expansion.point_of(outcome.iterate), policy, timing);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Referee)
{
    EXPECT_EQ(refereed_allocations(20), refereed_allocations(30));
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
