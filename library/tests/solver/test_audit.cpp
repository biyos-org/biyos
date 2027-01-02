#include "adapted.hpp"
#include "biyos/biyos.h"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/events/events.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "lines.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "pinned.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "solver/bricks.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/audit.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Checking;
using biyos::Complement;
using biyos::Deadline;
using biyos::Env;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Evaluation;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Registry;
using biyos::Stopping;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Blocks;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Ruling;
using biyos::presolve::Bounds;
using biyos::presolve::Engine;
using biyos::presolve::Reduction;
using biyos::solver::Point;
using biyos::solver::mpcc::Lift;
using biyos::solver::nlp::Audit;
using biyos::solver::nlp::Policies;
using biyos::solver::nlp::policies_of;
using biyos::solver::nlp::Presolved;
using biyos::solver::nlp::Problem;
using biyos::solver::nlp::Recheck;
using biyos::solver::nlp::Referee;
using biyos::stopping::Check;
using biyos::stopping::Misses;
using biyos::stopping::Policy;
using biyos::stopping::Record;
using biyos::test::adapted;
using biyos::test::column;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::reduction_of;
using biyos::test::shaped;
using Reals = std::vector<Real>;

const Reals kInside{0.5, 1.0};
const Reals kWideColumn{3.0, 0.5};
const Reals kWideRow{1.5, 1.5};
const Reals kBelow{-0.5, 0.5};
const Reals kPole{0.0};
constexpr Real kComplRel = 1e-4;
constexpr Real kSteep = 1e9;
constexpr Real kOutside = -1e-7;
constexpr std::string_view kInvariant = "postsolve against presolve";

Model user()
{
    const std::array columns{column(0.0, 2.0), column(0.0, 2.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = 0.0,
             .upper = 2.0}};
    return model_of(columns, lines);
}

Model loose()
{
    const std::array columns{column(-1.0, 4.0), column(0.0, 2.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = 0.0,
             .upper = 4.0}};
    return model_of(columns, lines);
}

Model tied()
{
    const std::array columns{column(-kInfinity, kInfinity), column(-kInfinity, kInfinity)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 0.1}, {.variable = 1, .coefficient = -1.0}},
             .lower = 0.0,
             .upper = 0.0}};
    return model_of(columns, lines);
}

Model steep(Real lower, Real upper)
{
    const std::array columns{column(0.0, 2.0)};
    const std::array lines{Line{.constant = 0.0,
                                .terms = {{.variable = 0, .coefficient = kSteep}},
                                .lower = lower,
                                .upper = upper}};
    return model_of(columns, lines);
}

Bounds below(Real upper)
{
    return {.lower = -kInfinity, .upper = upper, .band = {.absolute = 0.0, .relative = 0.0}};
}

Error caught(const std::function<void()> &body)
{
    try
    {
        body();
    }
    catch (const Error &error)
    {
        return error;
    }
    ADD_FAILURE() << "no error thrown";
    return {ErrorKind::InvalidArgument, "", "no error"};
}

struct Court
{
    Court(const Registry &registry,
          const Lookup &lookup,
          const Lookup &final,
          Problem &problem,
          Reduction reduced,
          Recheck recheck,
          Timing timing)
        : engine(registry, lookup, {}), reduction(std::move(reduced)),
          presolved(problem, reduction, engine), form(Form::build(presolved, lookup, timing)),
          policies{.accept = Policy(registry, lookup, Stopping::Kkt),
                   .final = Policy(registry, final, Stopping::Kkt)},
          referee(form,
                  {.presolved = presolved, .reduction = reduction, .engine = engine},
                  problem,
                  std::move(recheck),
                  lookup,
                  policies,
                  timing)
    {
    }

    const Engine engine;
    const Reduction reduction;
    Presolved presolved;
    const Form form;
    Policies policies;
    Referee referee;
};

class AuditTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
        env.events().add_hook(EventKind::Invariant, EventLevel::Error, keep_invariant());
    }

    Problem adapt()
    {
        evaluation.emplace(model, env.stream(), env.pool());
        return adapted(model, *evaluation, lookup);
    }

    Real share(const Model &other, Real x)
    {
        model = other;
        Problem problem = adapt();
        Court court = convene(problem, reduction_of(model), lookup);
        Iterate iterate(court.form.counts(), Blocks(court.form).size());
        iterate.x = {x};
        return court.referee.share(iterate).value();
    }

    Court convene(Problem &problem, Reduction reduction, const Lookup &final)
    {
        Recheck recheck = biyos::test::rechecked(model, problem, *evaluation, lookup);
        return {env.registry(),
                lookup,
                final,
                problem,
                std::move(reduction),
                std::move(recheck),
                timing};
    }

    void check(const Reduction &reduction, const Reals &x)
    {
        Problem problem = adapt();
        Audit audit(problem, reduction.matrix, lookup, env.stream());
        audit.check(x);
    }

    bool strong(Policy &policy)
    {
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        Record record;
        record.deadline = &deadline;
        TimingTree scratch;
        const biyos::stopping::Report &report =
            policy.decide(record, Timing{env.stream(), scratch});
        return std::ranges::find(report.checks, biyos::stopping::kStrong, &Check::name) !=
               report.checks.end();
    }

    biyos::Hook keep_invariant()
    {
        return [this](const Event &event) { invariants.push_back(event.text); };
    }

    Env env;
    Lookup lookup{env.options()};
    Model model = user();
    std::optional<Evaluation> evaluation;
    std::vector<std::string> invariants;
    TimingTree tree;
    Timing timing{env.stream(), tree};
};

}

TEST_F(AuditTest, Same)
{
    EXPECT_NO_THROW(check(reduction_of(model), kWideColumn));
    EXPECT_NO_THROW(check(reduction_of(model), kWideRow));
    EXPECT_TRUE(invariants.empty());
}

TEST_F(AuditTest, Inside)
{
    EXPECT_NO_THROW(check(reduction_of(loose()), kInside));
}

TEST_F(AuditTest, Column)
{
    const Error error = caught([&] { check(reduction_of(loose()), kWideColumn); });
    EXPECT_EQ(error.kind(), ErrorKind::Internal);
    EXPECT_NE(error.message().find(kInvariant), std::string::npos);
    EXPECT_NE(error.message().find("variable 0"), std::string::npos);
    EXPECT_EQ(invariants.size(), 1U);
}

TEST_F(AuditTest, Lower)
{
    const Error error = caught([&] { check(reduction_of(loose()), kBelow); });
    EXPECT_EQ(error.kind(), ErrorKind::Internal);
    EXPECT_NE(error.message().find("variable 0"), std::string::npos);
}

TEST_F(AuditTest, Row)
{
    const Error error = caught([&] { check(reduction_of(loose()), kWideRow); });
    EXPECT_EQ(error.kind(), ErrorKind::Internal);
    EXPECT_NE(error.message().find("constraint 0"), std::string::npos);
}

TEST_F(AuditTest, Removed)
{
    Reduction reduction = reduction_of(loose());
    reduction.matrix.remove(0);
    EXPECT_NO_THROW(check(reduction, kWideRow));
}

TEST_F(AuditTest, Tightened)
{
    Reduction reduction = reduction_of(model);
    const Bounds inner{.lower = 0.5, .upper = 1.5, .band = {.absolute = 0.0, .relative = 0.0}};
    const biyos::presolve::Column given = reduction.matrix.column(0);
    reduction.matrix.tighten_column(0, inner, given.origins, given.edges);
    EXPECT_NO_THROW(check(reduction, kInside));
}

TEST_F(AuditTest, Widened)
{
    Reduction reduction = reduction_of(model);
    const Bounds wide{.lower = 0.0, .upper = 4.0, .band = {.absolute = 0.0, .relative = 0.0}};
    const biyos::presolve::Column given = reduction.matrix.column(0);
    reduction.matrix.tighten_column(0, wide, given.origins, given.edges);
    const Error error = caught([&] { check(reduction, kWideColumn); });
    EXPECT_EQ(error.kind(), ErrorKind::Internal);
    EXPECT_NE(error.message().find("variable 0"), std::string::npos);
}

TEST_F(AuditTest, Undefined)
{
    model = shaped(BIYOS_OP_LOG, kPole.front(), 1.0);
    Reduction reduction = reduction_of(model);
    const biyos::presolve::Row given = reduction.matrix.row(0);
    ASSERT_TRUE(given.kept);
    EXPECT_NO_THROW(check(reduction, kPole));
    reduction.matrix.tighten_row(0, below(0.5), given.origins, given.edges);
    EXPECT_NO_THROW(check(reduction, kPole));
    EXPECT_TRUE(invariants.empty());
}

TEST_F(AuditTest, Freed)
{
    model = shaped(BIYOS_OP_LOG, kPole.front(), 1.0);
    Reduction reduction = reduction_of(model);
    const biyos::presolve::Row given = reduction.matrix.row(0);
    reduction.matrix.tighten_row(0, below(kInfinity), given.origins, given.edges);
    const Error error = caught([&] { check(reduction, kPole); });
    EXPECT_EQ(error.kind(), ErrorKind::Internal);
    EXPECT_NE(error.message().find("constraint 0"), std::string::npos);
}

TEST_F(AuditTest, Cheap)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Cheap));
    EXPECT_NO_THROW(check(reduction_of(loose()), kWideColumn));
    EXPECT_TRUE(invariants.empty());
}

TEST_F(AuditTest, Lifted)
{
    model.add_complements(
        std::array{Complement{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = 0}});
    EXPECT_NO_THROW(check(reduction_of(model), {0.5, 1.0, 1.5, 1.5}));
    EXPECT_TRUE(invariants.empty());
}

TEST_F(AuditTest, Referee)
{
    Problem problem = adapt();
    Court court = convene(problem, reduction_of(loose()), lookup);
    const Point point{.x = kWideColumn, .rows = {0.0}, .bounds = {0.0, 0.0}};
    const Error error = caught([&] { court.referee.verify(point, Misses::Counted); });
    EXPECT_EQ(error.kind(), ErrorKind::Internal);
}

TEST_F(AuditTest, Policies)
{
    Options lenient(env);
    lenient.set_double(Option::FeasAbs, 10.0);
    lenient.set_double(Option::FeasRel, 10.0);
    const Lookup relaxed(lenient);
    Problem problem = adapt();
    Court court = convene(problem, reduction_of(model), relaxed);
    Iterate iterate(court.form.counts(), Blocks(court.form).size());
    iterate.x = kWideColumn;
    EXPECT_FALSE(court.referee.judge(iterate).accepted);
    const auto verified = court.referee.verify(court.referee.recover(iterate), Misses::Counted);
    EXPECT_NE(verified.report.claim, biyos::Claim::None);
}

TEST_F(AuditTest, Ruling)
{
    env.options().set_double(Option::ComplRel, kComplRel);
    Problem problem = adapt();
    Court court = convene(problem, reduction_of(model), lookup);
    Iterate iterate(court.form.counts(), Blocks(court.form).size());
    iterate.x = kWideColumn;
    const Ruling ruling = court.referee.judge(iterate);
    EXPECT_FALSE(ruling.accepted);
    EXPECT_DOUBLE_EQ(ruling.threshold, kComplRel);
}

TEST_F(AuditTest, Held)
{
    EXPECT_EQ(share(steep(0.0, kInfinity), kOutside), 0.0);
    const Real gap = -kSteep * kOutside;
    EXPECT_DOUBLE_EQ(share(steep(gap, kInfinity), kOutside),
                     gap / Tolerances(lookup).allowance(gap, {}));
    const Real kept = share(steep(-kInfinity, -0.5 * gap), kOutside);
    EXPECT_GT(kept, 0.0);
    EXPECT_LT(kept, 1.0);
}

TEST_F(AuditTest, Distant)
{
    constexpr Real kHuge = 1e14 + 3.0;
    model = tied();
    Problem problem = adapt();
    Court court = convene(problem, reduction_of(model), lookup);
    Iterate iterate(court.form.counts(), Blocks(court.form).size());
    iterate.x = {1.0, 0.2};
    EXPECT_FALSE(court.referee.judge(iterate).accepted);
    EXPECT_FALSE(court.referee.distant());
    iterate.x = {kHuge, 0.1 * kHuge};
    EXPECT_FALSE(court.referee.judge(iterate).accepted);
    iterate.x = {1.0, 0.2};
    EXPECT_FALSE(court.referee.judge(iterate).accepted);
    EXPECT_TRUE(court.referee.distant());
}

TEST_F(AuditTest, Strong)
{
    Lift lifted;
    Policies plain = policies_of(env.registry(), lookup, Stopping::Kkt, lifted);
    EXPECT_FALSE(strong(plain.accept));
    EXPECT_FALSE(strong(plain.final));
    lifted.links.emplace_back();
    Policies paired = policies_of(env.registry(), lookup, Stopping::Kkt, lifted);
    EXPECT_FALSE(strong(paired.accept));
    EXPECT_TRUE(strong(paired.final));
}
