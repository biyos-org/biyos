#include "allocations.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "lines.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "presolve/engine.hpp"
#include "solver/bricks.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/nlp/verify.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Stopping;
using biyos::Timing;
using biyos::TimingTree;
using biyos::test::allocations;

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
    biyos::solver::nlp::Problem problem(model, evaluation, lookup);
    const biyos::presolve::Engine engine(env.registry(), lookup, {});
    biyos::solver::nlp::Presolved presolved(problem, biyos::test::reduction_of(model), engine);
    biyos::ipm::Form form = biyos::ipm::Form::build(presolved, lookup, timing);
    const biyos::Deadline deadline(lookup, env.clock(), env.interrupt());
    biyos::stopping::Policy policy(env.registry(), strict, Stopping::Kkt);
    biyos::solver::nlp::Referee referee(form, presolved, problem, std::move(policy), timing);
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
    biyos::solver::nlp::Problem problem(model, evaluation, lookup);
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
