#include "allocations.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/barrier/monotone.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/fixed.hpp"
#include "ipm/correct/inertia.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/filter.hpp"
#include "ipm/kkt/augmented.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/kkt/normal.hpp"
#include "ipm/newton/entries.hpp"
#include "ipm/pairs/penalty.hpp"
#include "ipm/saddle/curvature.hpp"
#include "ipm/solve.hpp"
#include "ipm/step/boundary.hpp"
#include "ipm/utils/probe.hpp"
#include "ipm/utils/trial.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"
#include "sparse.hpp"
#include "tally.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Deadline;
using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Registry;
using biyos::Stopping;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Augmented;
using biyos::ipm::Blocks;
using biyos::ipm::Boundary;
using biyos::ipm::Curvature;
using biyos::ipm::Engine;
using biyos::ipm::Filter;
using biyos::ipm::Fixed;
using biyos::ipm::Form;
using biyos::ipm::Inertial;
using biyos::ipm::Iterate;
using biyos::ipm::Kkt;
using biyos::ipm::Line;
using biyos::ipm::Loose;
using biyos::ipm::measure;
using biyos::ipm::Monotone;
using biyos::ipm::NewtonProbe;
using biyos::ipm::Normal;
using biyos::ipm::Outcome;
using biyos::ipm::Pair;
using biyos::ipm::Penalty;
using biyos::ipm::Problem;
using biyos::ipm::Recorder;
using biyos::ipm::Residuals;
using biyos::ipm::roles_of;
using biyos::ipm::Standing;
using biyos::ipm::Subproblem;
using biyos::ipm::Values;
using biyos::ipm::Violation;
using biyos::ipm::newton::diagonal_entries;
using biyos::ipm::newton::Entries;
using biyos::ipm::newton::Entry;
using biyos::ipm::newton::hessian_entries;
using biyos::ipm::newton::jacobian_entries;
using biyos::ipm::newton::member_entries;
using biyos::linalg::Columns;
using biyos::linalg::LinearSolver;
using biyos::linalg::Pattern;
using biyos::linalg::Refining;
using biyos::stopping::slots_of;
using biyos::test::allocated_bytes;
using biyos::test::allocations;
using biyos::test::Bound;
using biyos::test::Column;
using biyos::test::Function;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Sparse;
using biyos::test::Structure;
using biyos::test::Tally;

Quadratic problem()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0},
                                       {.lower = 2.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 3.0, .upper = 3.0}},
                                {.function = {.linear = {1.0, 0.0, -1.0}, .quadratic = {}},
                                 .bound = {.lower = -1.0, .upper = 4.0}}};
    return {{.linear = {1.0, 2.0, 3.0}, .quadratic = {}}, variables, rows};
}

Quadratic parallel(Real slope, Real target)
{
    const std::vector<Bound> variables(2, {.lower = -kInfinity, .upper = kInfinity});
    const std::vector<Row> rows{{.function = {.linear = {1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = 1.5, .upper = 1.5}},
                                {.function = {.linear = {1.0, slope}, .quadratic = {}},
                                 .bound = {.lower = target, .upper = target}}};
    const Function objective{.linear = {0.0, 0.0}, .quadratic = {1.0, 0.0, 0.0, 1.0}};
    return {objective, variables, rows, Structure::Diagonal};
}

struct Pass
{
    Pass(Form &built, const Tolerances &tolerances)
        : form(built), blocks(built), values(built.values()),
          iterate(built.counts(), blocks.size()), residuals(built.counts(), blocks.size()),
          recorder(built, blocks, tolerances), hessian(to_size(built.hessian_pattern().entries())),
          weights(to_size(built.counts().rows), 1.0)
    {
    }

    void run(Timing timing)
    {
        form.evaluate(iterate.x, values, timing);
        form.hessian(iterate.x, 1.0, weights, hessian, timing);
        measure(form, blocks, values, iterate, 0.1, residuals, timing);
        recorder.record(values, iterate, residuals, timing);
    }

    Form &form;
    Blocks blocks;
    Values values;
    Iterate iterate;
    Residuals residuals;
    Recorder recorder;
    std::vector<Real> hessian;
    std::vector<Real> weights;
};

Quadratic disc()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {0.0, 0.0}, .quadratic = {2.0, 0.0, 0.0, 2.0}},
         .bound = {.lower = -kInfinity, .upper = 1.0}}};
    return {{.linear = {1.0, 2.0}, .quadratic = {}}, variables, rows};
}

std::size_t solve_allocations(Env &env,
                              int limit,
                              std::string_view barrier,
                              std::string_view restore = "feasibility")
{
    Options options(env);
    options.set_int(Option::IterationLimit, limit);
    options.set_string(Option::IpmBarrier, barrier);
    options.set_string(Option::IpmRestore, restore);
    const Lookup lookup(options);
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    const std::vector<Real> start{0.5, 2.0, 0.5};
    const std::size_t before = allocations();
    const Outcome outcome = biyos::ipm::solve(form,
                                              {.start = start},
                                              env.registry(),
                                              lookup,
                                              Stopping::Kkt,
                                              deadline,
                                              timing,
                                              nullptr);
    const std::size_t after = allocations();
    EXPECT_EQ(outcome.iterations, Index{limit});
    return after - before;
}

void probe_sweep(Augmented &kkt, NewtonProbe &probe, Pass &pass, Real delta, Timing timing)
{
    kkt.assemble(pass.iterate, pass.values, pass.hessian, {.w = delta, .c = delta}, {}, timing);
    kkt.factor(timing);
    probe.clear();
    for (const Real mu : {0.1, 0.01, 1.0, 0.5})
    {
        probe.lengths(probe.direction(mu), 0.99);
    }
}

constexpr std::array<std::optional<Index>, 2> kDense{std::nullopt, Index{0}};

std::vector<std::unique_ptr<Kkt>> bricks(const Registry &registry, const Lookup &lookup)
{
    const Refining::Settings settings = biyos::linalg::settings_of(lookup);
    const Tolerances tolerances(lookup);
    std::vector<std::unique_ptr<Kkt>> made;
    made.push_back(std::make_unique<Augmented>(registry.make<Refining>("classic", lookup),
                                               settings,
                                               tolerances));
    for (const std::optional<Index> dense : kDense)
    {
        made.push_back(std::make_unique<Normal>(registry.make<Refining>("classic", lookup),
                                                settings,
                                                tolerances,
                                                dense));
    }
    return made;
}

Column tall_column(Index first, Index length, Index stride, Index height)
{
    std::vector<Index> rows;
    for (Index k = 0; k < length; ++k)
    {
        rows.push_back((first + k * stride) % height);
    }
    std::ranges::sort(rows);
    return {.cost = 1.0,
            .bound = {.lower = 0.0, .upper = 4.0},
            .rows = std::move(rows),
            .values = std::vector<Real>(to_size(length), 1.0)};
}

struct Shape
{
    Index height;
    Index columns;
    Index length;
    Index stride;
};

std::size_t products_of(const Shape &shape)
{
    return to_size(shape.columns) * to_size(shape.length * (shape.length + 1) / 2);
}

Sparse tall(const Shape &shape)
{
    std::vector<Column> columns;
    for (Index i = 0; i < shape.height; ++i)
    {
        columns.push_back(tall_column(i, 1, 1, shape.height));
    }
    for (Index j = 0; j < shape.columns; ++j)
    {
        columns.push_back(tall_column(j, shape.length, shape.stride, shape.height));
    }
    const Bound one{.lower = 1.0, .upper = 1.0};
    return {columns, std::vector<Bound>(to_size(shape.height), one)};
}

std::size_t taken(const Shape &shape, std::string_view kkt)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    env.options().set_string(Option::IpmKkt, kkt);
    const Lookup lookup(env.options());
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Sparse problem = tall(shape);
    Form form = Form::build(problem, lookup, timing);
    const Blocks blocks(form);
    const std::unique_ptr<LinearSolver> solver = env.registry().select<LinearSolver>(lookup);
    const std::size_t before = allocated_bytes();
    roles_of(env.registry(), lookup, form, timing).kkt->prepare(form, blocks, *solver, timing);
    return allocated_bytes() - before;
}

std::size_t shifted(Kkt &kkt, Pass &pass, LinearSolver &solver, Timing timing)
{
    Iterate direction(pass.form.counts(), pass.blocks.size());
    kkt.prepare(pass.form, pass.blocks, solver, timing);
    const std::size_t first = allocations();
    kkt.assemble(pass.iterate, pass.values, pass.hessian, {.w = 1e-4, .c = 1e-9}, {}, timing);
    kkt.factor(timing);
    kkt.solve(pass.residuals, 0.1, direction, timing);
    kkt.refine(pass.residuals, 0.1, direction, timing);
    return allocations() - first;
}

}

TEST(AllocationTest, Ipm)
{
    Env env;
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, Lookup(env.options()), timing);
    Pass pass(form, Tolerances(Lookup(env.options())));
    pass.run(timing);
    const std::size_t first = allocations();
    pass.run(timing);
    pass.run(timing);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Entries)
{
    const Pattern hessian(3, std::vector<Offset>{0, 3, 5, 6}, std::vector<Index>{0, 1, 2, 1, 2, 2});
    const std::size_t before = allocations();
    const Entries entries = hessian_entries(hessian);
    EXPECT_EQ(allocations() - before, 1);
    EXPECT_EQ(entries.size(), 6);
}

TEST(AllocationTest, Blocks)
{
    const Columns jacobian(3, std::vector<Offset>{0, 3, 5}, std::vector<Index>{0, 1, 2, 0, 2});
    const std::vector<Index> members{0, 1, 2, 3, 4};
    const std::size_t before = allocations();
    const Entries jacobian_part = jacobian_entries(jacobian, 2);
    const Entries member_part = member_entries(members, 2, 2);
    const Entries diagonal_part = diagonal_entries(5);
    EXPECT_EQ(allocations() - before, 3);
    EXPECT_EQ(jacobian_part.size() + member_part.size() + diagonal_part.size(), 15);
}

TEST(AllocationTest, Record)
{
    Env env;
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, Lookup(env.options()), timing);
    Pass pass(form, Tolerances(Lookup(env.options())));
    pass.run(timing);
    Recorder recorder(form, pass.blocks, Tolerances(Lookup(env.options())));
    const std::size_t first = allocations();
    recorder.record(pass.values, pass.iterate, pass.residuals, timing);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Pairs)
{
    Env env;
    const Lookup lookup(env.options());
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Quadratic quadratic = problem();
    const std::vector<Pair> pairs{{.p = {.variable = 0}, .q = {.variable = 2, .sign = -1.0}}};
    Penalty brick;
    Problem &penalty = brick.prepare(quadratic, pairs, Tolerances(lookup), timing);
    const std::vector<Real> x{0.5, 2.0, -4.0};
    const std::vector<Real> weights{1.0, 1.0};
    std::vector<Real> gradient(x.size());
    std::vector<Real> rows(weights.size());
    std::vector<Real> hessian(to_size(penalty.hessian_pattern().entries()));
    const std::vector<Real> slopes{-1.0, 0.0, 1.0};
    const Standing standing{.mu = 0.5, .slopes = slopes};
    penalty.reweight(standing, x);
    const std::size_t first = allocations();
    penalty.reweight(standing, x);
    penalty.trial(x, rows);
    penalty.gradient(x, gradient);
    penalty.hessian(x, 1.0, weights, hessian);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Kkt)
{
    const std::unique_ptr<Env> env = biyos::test::linalg_env();
    const Lookup lookup(env->options());
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, lookup, timing);
    Pass pass(form, Tolerances(lookup));
    pass.iterate.x.assign(pass.iterate.x.size(), 0.5);
    pass.iterate.s.assign(pass.iterate.s.size(), 0.5);
    pass.iterate.w.assign(pass.iterate.w.size(), 1.0);
    pass.run(timing);
    Iterate direction(form.counts(), pass.blocks.size());
    for (const std::string &name : env->registry().names<LinearSolver>())
    {
        SCOPED_TRACE(name);
        const std::unique_ptr<LinearSolver> solver =
            env->registry().make<LinearSolver>(name, lookup);
        Augmented kkt(env->registry().make<Refining>("classic", lookup),
                      biyos::linalg::settings_of(lookup),
                      Tolerances(lookup));
        kkt.prepare(form, pass.blocks, *solver, timing);
        kkt.assemble(pass.iterate, pass.values, pass.hessian, Fixed().first(0.1, 0.0), {}, timing);
        kkt.factor(timing);
        kkt.solve(pass.residuals, 0.1, direction, timing);
        const std::size_t first = allocations();
        kkt.assemble(pass.iterate, pass.values, pass.hessian, {.w = 1e-6, .c = 1e-6}, {}, timing);
        kkt.factor(timing);
        kkt.solve(pass.residuals, 0.01, direction, timing);
        EXPECT_EQ(allocations(), first);
    }
}

TEST(AllocationTest, Products)
{
    const Shape narrow{.height = 200, .columns = 4000, .length = 20, .stride = 1};
    EXPECT_LT(taken(narrow, "normal"), products_of(narrow) * sizeof(Entry));
}

TEST(AllocationTest, Choice)
{
    const Shape wide{.height = 3000, .columns = 500, .length = 60, .stride = 47};
    const std::size_t choosing = taken(wide, "auto") - taken(wide, "augmented");
    EXPECT_LT(choosing, products_of(wide) * sizeof(Entry));
}

TEST(AllocationTest, Shifted)
{
    const std::unique_ptr<Env> env = biyos::test::linalg_env();
    const Lookup lookup(env->options());
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    Quadratic taken = parallel(1e-5, 1.500015);
    Quadratic refused = parallel(0.0, 2.5);
    for (Quadratic *model : {&taken, &refused})
    {
        Form form = Form::build(*model, lookup, timing);
        Pass pass(form, Tolerances(lookup));
        pass.iterate.x.assign(pass.iterate.x.size(), 0.5);
        pass.run(timing);
        for (const std::string &name : env->registry().names<LinearSolver>())
        {
            SCOPED_TRACE(name);
            const std::unique_ptr<LinearSolver> solver =
                env->registry().make<LinearSolver>(name, lookup);
            for (const std::unique_ptr<Kkt> &kkt : bricks(env->registry(), lookup))
            {
                shifted(*kkt, pass, *solver, timing);
            }
            for (const std::unique_ptr<Kkt> &kkt : bricks(env->registry(), lookup))
            {
                EXPECT_EQ(shifted(*kkt, pass, *solver, timing), 0U);
            }
        }
    }
}

TEST(AllocationTest, Probe)
{
    const std::unique_ptr<Env> env = biyos::test::linalg_env();
    const Lookup lookup(env->options());
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, lookup, timing);
    Pass pass(form, Tolerances(lookup));
    pass.iterate.x.assign(pass.iterate.x.size(), 0.5);
    pass.iterate.s.assign(pass.iterate.s.size(), 0.5);
    pass.iterate.w.assign(pass.iterate.w.size(), 1.0);
    pass.run(timing);
    const std::unique_ptr<LinearSolver> solver = env->registry().select<LinearSolver>(lookup);
    Augmented kkt(env->registry().make<Refining>("classic", lookup),
                  biyos::linalg::settings_of(lookup),
                  Tolerances(lookup));
    kkt.prepare(form, pass.blocks, *solver, timing);
    Boundary step;
    step.prepare(pass.blocks);
    NewtonProbe probe({kkt, step},
                      {pass.iterate, pass.residuals},
                      form.counts(),
                      pass.blocks.size(),
                      timing);
    probe_sweep(kkt, probe, pass, 0.0, timing);
    probe_sweep(kkt, probe, pass, 1e-6, timing);
    const std::size_t first = allocations();
    probe_sweep(kkt, probe, pass, 0.0, timing);
    probe_sweep(kkt, probe, pass, 1e-6, timing);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Saddle)
{
    const std::unique_ptr<Env> env = biyos::test::linalg_env();
    const Lookup lookup(env->options());
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, lookup, timing);
    const Tolerances tolerances(lookup);
    Pass pass(form, tolerances);
    pass.iterate.x.assign(pass.iterate.x.size(), 0.5);
    pass.iterate.s.assign(pass.iterate.s.size(), 0.5);
    pass.iterate.w.assign(pass.iterate.w.size(), 1.0);
    pass.run(timing);
    const std::unique_ptr<LinearSolver> solver = env->registry().select<LinearSolver>(lookup);
    Augmented kkt(env->registry().make<Refining>("classic", lookup),
                  biyos::linalg::settings_of(lookup),
                  tolerances);
    kkt.prepare(form, pass.blocks, *solver, timing);
    Boundary step;
    step.prepare(pass.blocks);
    const Violation violation(form, tolerances);
    Line line(form,
              pass.blocks,
              violation,
              tolerances,
              {pass.values, pass.iterate, pass.iterate, pass.residuals},
              {kkt, step},
              timing);
    Curvature curvature(form, pass.blocks, pass.iterate, kkt, 0, timing);
    const std::vector<Real> multipliers(pass.iterate.lambda.size(), 1.0);
    const Loose loose{.rows = pass.values.rows, .multipliers = multipliers};
    kkt.assemble(pass.iterate, pass.values, pass.hessian, {.w = 1.0, .c = 0.0}, {}, timing);
    kkt.factor(timing);
    curvature.negative(pass.hessian, loose);
    line.arc(curvature.direction(), 0.5, 0.1);
    Inertial correction;
    const std::size_t first = allocations();
    correction.remember();
    kkt.remember();
    kkt.assemble(pass.iterate, pass.values, pass.hessian, {.w = 2.0, .c = 0.0}, {}, timing);
    kkt.factor(timing);
    kkt.recall();
    correction.recall();
    curvature.negative(pass.hessian, loose);
    line.arc(curvature.direction(), 0.25, 0.1);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Step)
{
    Env env;
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, Lookup(env.options()), timing);
    Pass pass(form, Tolerances(Lookup(env.options())));
    pass.iterate.x.assign(pass.iterate.x.size(), 0.5);
    pass.iterate.s.assign(pass.iterate.s.size(), 0.5);
    pass.iterate.w.assign(pass.iterate.w.size(), 1.0);
    Iterate direction(form.counts(), pass.blocks.size());
    direction.x.assign(direction.x.size(), -1.0);
    direction.w.assign(direction.w.size(), -1.0);
    Boundary step;
    step.prepare(pass.blocks);
    step.lengths(pass.iterate, direction, 0.1, timing);
    step.reset(pass.iterate, 0.1, timing);
    const std::size_t first = allocations();
    step.lengths(pass.iterate, direction, 0.01, timing);
    step.reset(pass.iterate, 0.01, timing);
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Barrier)
{
    Env env;
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, Lookup(env.options()), timing);
    const Blocks blocks(form);
    const std::vector<Real> u(to_size(blocks.size()), 1.0);
    const std::vector<Real> w(to_size(blocks.size()), 0.011);
    const Subproblem subproblem{.u = u,
                                .w = w,
                                .stationarity = 0.0,
                                .primal = 0.0,
                                .scale = 1.0,
                                .threshold = 1e-6,
                                .error = 0.0};
    Monotone barrier;
    Tally probe;
    barrier.prepare(blocks);
    barrier.update(barrier.start(), subproblem, probe, timing);
    const std::size_t first = allocations();
    EXPECT_LT(barrier.update(barrier.start(), subproblem, probe, timing).mu, barrier.start());
    barrier.accepted(barrier.start());
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Filter)
{
    const std::unique_ptr<Env> env = biyos::test::linalg_env();
    const Lookup lookup(env->options());
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, lookup, timing);
    Pass pass(form, Tolerances(lookup));
    pass.iterate.x.assign(pass.iterate.x.size(), 0.5);
    pass.iterate.s.assign(pass.iterate.s.size(), 0.5);
    pass.iterate.w.assign(pass.iterate.w.size(), 1.0);
    pass.run(timing);
    Iterate direction(form.counts(), pass.blocks.size());
    direction.x.assign(direction.x.size(), 0.25);
    direction.s.assign(direction.s.size(), -0.25);
    const Violation violation(form, Tolerances(lookup));
    const std::unique_ptr<LinearSolver> solver = env->registry().select<LinearSolver>(lookup);
    Augmented kkt(env->registry().make<Refining>("classic", lookup),
                  biyos::linalg::settings_of(lookup),
                  Tolerances(lookup));
    kkt.prepare(form, pass.blocks, *solver, timing);
    kkt.assemble(pass.iterate, pass.values, pass.hessian, Fixed().first(0.1, 0.0), {}, timing);
    kkt.factor(timing);
    Boundary step;
    step.prepare(pass.blocks);
    Line line(form,
              pass.blocks,
              violation,
              Tolerances(lookup),
              {pass.values, pass.iterate, direction, pass.residuals},
              {kkt, step},
              timing);
    Filter filter;
    filter.prepare({.iterations = 4, .unit = 1.0});
    filter.accept(line, {.primal = 1.0, .dual = 1.0}, 0.1, timing);
    ASSERT_TRUE(std::isfinite(line.correct(1.0, 0.1).measures.theta));
    const std::size_t first = allocations();
    for (const Real mu : {0.05, 0.01, 0.005})
    {
        filter.accept(line, {.primal = 1.0, .dual = 1.0}, mu, timing);
        line.correct(1.0, mu);
    }
    EXPECT_EQ(allocations(), first);
    EXPECT_FALSE(filter.corners().empty());
}

TEST(AllocationTest, Engine)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    EXPECT_EQ(solve_allocations(env, 1, "monotone"), solve_allocations(env, 4, "monotone"));
}

std::size_t restore_allocations(Env &env, TimingTree &tree, int limit)
{
    Options options(env);
    options.set_int(Option::IterationLimit, limit);
    options.set_string(Option::IpmGlobalize, "filter");
    options.set_string(Option::IpmCorrect, "inertia");
    options.set_string(Option::IpmRestore, "feasibility");
    const Lookup lookup(options);
    const Timing timing{env.stream(), tree};
    Quadratic quadratic = disc();
    Form form = Form::build(quadratic, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    const std::vector<Real> start{3.0, 3.0};
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    const std::size_t before = allocations();
    const Outcome outcome = engine.run(start, 0, nullptr);
    const std::size_t after = allocations();
    EXPECT_EQ(outcome.iterations, Index{limit});
    EXPECT_EQ(outcome.report.status, biyos::TerminationStatus::IterationLimit);
    return after - before;
}

TEST(AllocationTest, Restore)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    TimingTree tree;
    restore_allocations(env, tree, 4);
    EXPECT_EQ(restore_allocations(env, tree, 2), restore_allocations(env, tree, 4));
}

TEST(AllocationTest, Unrestored)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    EXPECT_EQ(solve_allocations(env, 4, "monotone", "feasibility"),
              solve_allocations(env, 4, "monotone", "none"));
}

TEST(AllocationTest, Probing)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    EXPECT_EQ(solve_allocations(env, 1, "probing"), solve_allocations(env, 4, "probing"));
}

TEST(AllocationTest, Spans)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    Options options(env);
    options.set_int(Option::IterationLimit, 4);
    options.set_string(Option::IpmBarrier, "probing");
    const Lookup lookup(options);
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Quadratic quadratic = problem();
    Form form = Form::build(quadratic, lookup, timing);
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    Engine engine(form,
                  roles_of(env.registry(), lookup, form, timing),
                  env.registry(),
                  lookup,
                  Stopping::Kkt,
                  slots_of(Stopping::Kkt),
                  deadline,
                  timing);
    const TimingTree::Node *const nodes = tree.nodes().data();
    engine.run(std::vector<Real>{0.5, 2.0, 0.5}, 0, nullptr);
    EXPECT_EQ(tree.nodes().data(), nodes);
}

TEST(AllocationTest, Quality)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    EXPECT_EQ(solve_allocations(env, 1, "quality"), solve_allocations(env, 4, "quality"));
}

TEST(AllocationTest, Centrality)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    EXPECT_EQ(solve_allocations(env, 1, "centrality"), solve_allocations(env, 4, "centrality"));
}
