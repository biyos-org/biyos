#include "linalg/refine/classic.hpp"
#include "linalg/refine/none.hpp"
#include "linalg/refine/refine.hpp"

#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/image.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::identical;
using biyos::Index;
using biyos::Lookup;
using biyos::Option;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::linalg::Backward;
using biyos::linalg::Block;
using biyos::linalg::Classic;
using biyos::linalg::Hints;
using biyos::linalg::Image;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Part;
using biyos::linalg::Pattern;
using biyos::linalg::Refinement;
using biyos::linalg::Refining;
using biyos::linalg::Report;
using biyos::linalg::settings_of;
using biyos::linalg::Symmetric;
using biyos::linalg::Tile;
using biyos::linalg::Unrefined;
using biyos::test::assemble;
using biyos::test::brick_name;
using biyos::test::Contract;
using biyos::test::indefinite;
using biyos::test::linalg_env;
using biyos::test::refusal;
using biyos::test::registered;
using biyos::test::System;

using Outcome = Refinement::Outcome;
using Settings = Refining::Settings;

constexpr Real kEpsilon = std::numeric_limits<Real>::epsilon();
constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kOffset = 1e-6;
constexpr Real kTarget = 0x1p-40;
constexpr int kTries = 8;

Matrix scaled(const Matrix &matrix, Real factor)
{
    std::vector<Real> values(matrix.values().begin(), matrix.values().end());
    for (Real &value : values)
    {
        value *= factor;
    }
    return {matrix.pattern(), std::move(values)};
}

Matrix perturbed(const Matrix &matrix)
{
    std::vector<Real> values(matrix.values().begin(), matrix.values().end());
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        values[k] *= 1.0 + kOffset * static_cast<Real>(static_cast<int>(k % 3) - 1);
    }
    return {matrix.pattern(), std::move(values)};
}

Real ratio_of(Real next, Real now)
{
    Real ratio = next / now;
    for (int k = 0; k < kTries && !identical(ratio * now, next); ++k)
    {
        ratio = std::nextafter(ratio, ratio * now < next ? 1.0 : 0.0);
    }
    return ratio;
}

Block filled(Index rows, Index columns, Real value)
{
    Block block(rows, columns);
    std::ranges::fill(block.values(), value);
    return block;
}

class Idle final : public LinearSolver
{
  public:
    Capabilities capabilities() const noexcept override { return {}; }

  private:
    void do_analyse(const Pattern &, const Hints &, Report &, Timing) override {}
    void do_factor(std::span<const Real>, Report &report, Timing, const biyos::Deadline *) override
    {
        report.claim = Report::Claim::Exact;
    }
    void do_solve(Part, Tile<Real> panel, Timing) override
    {
        for (Index j = 0; j < panel.columns(); ++j)
        {
            for (Index i = 0; i < panel.rows(); ++i)
            {
                panel.at(i, j) = 0.0;
            }
        }
    }
    bool do_improve() override { return false; }
};

class Counted
{
  public:
    explicit Counted(const Matrix &matrix) : symmetric_(matrix) {}

    void apply(std::span<const Real> x, const Image &y) const
    {
        ++passes_;
        symmetric_.apply(x, y);
    }

    Index passes() const { return std::exchange(passes_, 0); }

  private:
    Symmetric symmetric_;
    mutable Index passes_ = 0;
};

class RefineTest : public testing::Test
{
  protected:
    void factored(const Matrix &matrix)
    {
        solver_->analyse(matrix.pattern(), {}, timing_);
        solver_->factor(matrix.values(), timing_);
    }

    Block right(Index columns) const
    {
        const Block ones = filled(size(), columns, 1.0);
        Block b(size(), columns);
        for (Index j = 0; j < columns; ++j)
        {
            Symmetric(matrix()).apply(ones.column(j), b.column(j));
        }
        return b;
    }

    Index passes(const Counted &a)
    {
        const Block b = right(1);
        Block x = filled(size(), 1, 1.0 + kOffset);
        const Refinement result = classic_.refine(a, *solver_, b, x, capped(1), timing_).front();
        EXPECT_EQ(result.steps, 1);
        return a.passes();
    }

    Refinement refined(Refining &brick, const Block &b, Block &x, const Settings &settings)
    {
        brick.prepare(size(), b.columns());
        return brick.refine(Symmetric(matrix()), *solver_, b, x, settings, timing_)[0];
    }

    Refinement refined(const Block &b, Block &x, const Settings &settings)
    {
        return refined(classic_, b, x, settings);
    }

    Backward measured(const Block &b, const Block &x)
    {
        Block copy = x;
        return refined(unrefined_, b, copy, defaults_).backward;
    }

    std::string refused(const Settings &settings)
    {
        const Block b = right(1);
        Block x = filled(size(), 1, 1.0);
        return refusal([&] { refined(b, x, settings); });
    }

    Settings capped(int cap) const
    {
        Settings settings = defaults_;
        settings.cap = cap;
        return settings;
    }

    const Matrix &matrix() const { return system_.matrix; }
    Index size() const { return matrix().pattern().size(); }

    std::unique_ptr<Env> env_ = linalg_env();
    TimingTree tree_;
    Timing timing_{env_->stream(), tree_};
    System system_ = indefinite(5, {.primal = 14, .dual = 6, .links = 3});
    std::unique_ptr<LinearSolver> solver_ =
        env_->registry().make<LinearSolver>("lapack", Lookup(env_->options()));
    Settings defaults_ = settings_of(Lookup(env_->options()));
    Classic classic_;
    Unrefined unrefined_;
};

}

TEST_F(RefineTest, Converged)
{
    factored(perturbed(matrix()));
    const Block b = right(1);
    Block x = b;
    solver_->solve(Part::All, x, timing_);
    Settings settings = defaults_;
    settings.target = kTarget;
    const Backward before = measured(b, x);
    const Refinement result = refined(b, x, settings);
    EXPECT_GT(before.worst(), kTarget);
    EXPECT_EQ(result.outcome, Outcome::Converged);
    EXPECT_LE(result.backward.worst(), kTarget);
    EXPECT_GE(result.steps, 1);
    EXPECT_LE(result.steps, settings.cap);
}

TEST_F(RefineTest, Stalled)
{
    factored(scaled(matrix(), 3.0));
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0 + kOffset);
    const Backward before = measured(b, x);
    const Refinement result = refined(b, x, defaults_);
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_EQ(result.steps, 1);
    EXPECT_LT(result.backward.worst(), before.worst());
    EXPECT_GT(result.backward.worst(), defaults_.ratio * before.worst());
}

TEST_F(RefineTest, Capped)
{
    factored(scaled(matrix(), 5.0 / 3.0));
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0 + kOffset);
    const Backward before = measured(b, x);
    const Refinement result = refined(b, x, capped(3));
    EXPECT_EQ(result.outcome, Outcome::Capped);
    EXPECT_EQ(result.steps, 3);
    EXPECT_LT(result.backward.worst(), 0.1 * before.worst());
    EXPECT_GT(result.backward.worst(), defaults_.target);
}

TEST_F(RefineTest, Undone)
{
    factored(scaled(matrix(), -1.0));
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0 + kOffset);
    const Block start = x;
    const Backward before = measured(b, x);
    const Refinement result = refined(b, x, defaults_);
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_EQ(result.steps, 0);
    EXPECT_TRUE(identical(result.backward.omega1, before.omega1));
    EXPECT_TRUE(identical(result.backward.omega2, before.omega2));
    EXPECT_TRUE(std::ranges::equal(x.values(), start.values(), identical));
}

TEST_F(RefineTest, Close)
{
    factored(scaled(matrix(), 3.0));
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0 + kOffset);
    Settings settings = defaults_;
    settings.target = 0.7 * measured(b, x).worst();
    const Refinement result = refined(b, x, settings);
    EXPECT_EQ(result.outcome, Outcome::Converged);
    EXPECT_EQ(result.steps, 1);
}

TEST_F(RefineTest, Passes)
{
    factored(perturbed(matrix()));
    const Counted a(matrix());
    classic_.prepare(size(), 1);
    EXPECT_EQ(passes(a), 3);
    EXPECT_EQ(passes(a), 2);
    classic_.forget();
    EXPECT_EQ(passes(a), 3);
    classic_.prepare(size(), 1);
    EXPECT_EQ(passes(a), 3);
}

TEST_F(RefineTest, Forgotten)
{
    Block b(2, 1);
    b.at(0, 0) = 0x1p-60;
    b.at(1, 0) = 3.0;
    Block x(2, 1);
    x.at(0, 0) = 0.0;
    x.at(1, 0) = -1.0;
    unrefined_.prepare(2, 1);
    for (const Real pivot : {2.0, 8.0})
    {
        const Matrix diagonal = assemble(2, {{0, 0, pivot}, {1, 1, -3.0}});
        unrefined_.forget();
        const Refinement result =
            unrefined_.refine(Symmetric(diagonal), *solver_, b, x, defaults_, timing_).front();
        EXPECT_TRUE(identical(result.backward.omega2, 0x1p-60 / pivot));
    }
}

TEST_F(RefineTest, AtTarget)
{
    factored(matrix());
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0 + kOffset);
    Settings settings = defaults_;
    settings.target = measured(b, x).worst();
    const Refinement result = refined(b, x, settings);
    EXPECT_EQ(result.outcome, Outcome::Converged);
    EXPECT_EQ(result.steps, 0);
}

TEST_F(RefineTest, Unchanged)
{
    Idle idle;
    idle.analyse(matrix().pattern(), {}, timing_);
    idle.factor(matrix().values(), timing_);
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0 + kOffset);
    classic_.prepare(size(), 1);
    const Refinement result =
        classic_.refine(Symmetric(matrix()), idle, b, x, defaults_, timing_)[0];
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_EQ(result.steps, 0);
}

TEST_F(RefineTest, Exact)
{
    const Matrix diagonal = assemble(2, {{0, 0, 2.0}, {1, 1, -4.0}});
    solver_->analyse(diagonal.pattern(), {}, timing_);
    solver_->factor(diagonal.values(), timing_);
    Block b(2, 1);
    b.at(0, 0) = 2.0;
    b.at(1, 0) = -4.0;
    Block x = filled(2, 1, 1.0);
    classic_.prepare(2, 1);
    const Settings settings = capped(0);
    const Refinement result =
        classic_.refine(Symmetric(diagonal), *solver_, b, x, settings, timing_)[0];
    EXPECT_EQ(result.outcome, Outcome::Converged);
    EXPECT_EQ(result.steps, 0);
    EXPECT_TRUE(identical(result.backward.worst(), 0.0));
}

TEST_F(RefineTest, NoSteps)
{
    factored(matrix());
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0 + kOffset);
    const Block start = x;
    const Refinement result = refined(b, x, capped(0));
    EXPECT_EQ(result.outcome, Outcome::Capped);
    EXPECT_EQ(result.steps, 0);
    EXPECT_GT(result.backward.worst(), defaults_.target);
    EXPECT_TRUE(std::ranges::equal(x.values(), start.values(), identical));
}

TEST_F(RefineTest, Unrefined)
{
    factored(matrix());
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0 + kOffset);
    const Block start = x;
    const Refinement result = refined(unrefined_, b, x, defaults_);
    EXPECT_EQ(result.outcome, Outcome::Capped);
    EXPECT_EQ(result.steps, 0);
    EXPECT_GT(result.backward.worst(), defaults_.target);
    EXPECT_TRUE(std::ranges::equal(x.values(), start.values(), identical));
    Settings loose = defaults_;
    loose.target = result.backward.worst();
    EXPECT_EQ(refined(unrefined_, b, x, loose).outcome, Outcome::Converged);
}

TEST_F(RefineTest, Columns)
{
    factored(scaled(matrix(), 5.0 / 3.0));
    const Block b = right(2);
    Block x = filled(size(), 2, 1.0 + kOffset);
    std::ranges::fill(x.column(1), 1.0 - 1e3 * kOffset);
    Block first = filled(size(), 1, 1.0 + kOffset);
    Block second = filled(size(), 1, 1.0 - 1e3 * kOffset);
    const Block column = right(1);
    classic_.prepare(size(), 2);
    const std::span<const Refinement> both =
        classic_.refine(Symmetric(matrix()), *solver_, b, x, capped(2), timing_);
    ASSERT_EQ(both.size(), 2U);
    const std::vector<Refinement> results(both.begin(), both.end());
    const Refinement alone = refined(column, first, capped(2));
    const Refinement other = refined(column, second, capped(2));
    EXPECT_TRUE(identical(results[0].backward.worst(), alone.backward.worst()));
    EXPECT_TRUE(identical(results[1].backward.worst(), other.backward.worst()));
    EXPECT_GT(results[1].backward.worst(), results[0].backward.worst());
    EXPECT_TRUE(std::ranges::equal(x.column(0), first.column(0), identical));
    EXPECT_TRUE(std::ranges::equal(x.column(1), second.column(0), identical));
}

TEST_F(RefineTest, Matching)
{
    factored(perturbed(matrix()));
    const Block b = right(1);
    for (const int cap : {0, 1, 2, 10})
    {
        Block x = filled(size(), 1, 0.0);
        const Refinement result = refined(b, x, capped(cap));
        const Backward again = measured(b, x);
        EXPECT_TRUE(identical(result.backward.omega1, again.omega1));
        EXPECT_TRUE(identical(result.backward.omega2, again.omega2));
        EXPECT_LE(result.steps, cap);
    }
}

TEST_F(RefineTest, Timed)
{
    factored(matrix());
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0);
    refined(b, x, defaults_);
    const auto named = [](const TimingTree::Node &node) { return node.name == "refine"; };
    EXPECT_EQ(std::ranges::count_if(tree_.nodes(), named), 1);
}

TEST_F(RefineTest, Settings)
{
    EXPECT_TRUE(identical(defaults_.target, kEpsilon));
    EXPECT_TRUE(identical(defaults_.ratio, 0.5));
    EXPECT_EQ(defaults_.cap, 10);
    env_->options().set_double(Option::RefineTarget, 1e-10);
    env_->options().set_double(Option::RefineRatio, 0.25);
    env_->options().set_int(Option::RefineCap, 4);
    const Settings settings = settings_of(Lookup(env_->options()));
    EXPECT_TRUE(identical(settings.target, 1e-10));
    EXPECT_TRUE(identical(settings.ratio, 0.25));
    EXPECT_EQ(settings.cap, 4);
}

TEST_F(RefineTest, Limits)
{
    factored(matrix());
    const Block b = right(1);
    Block x = filled(size(), 1, 1.0 + kOffset);
    const Settings low{.target = 0.0, .ratio = 0.0, .cap = 0};
    EXPECT_EQ(refined(b, x, low).outcome, Outcome::Capped);
    const Settings high{.target = kInfinity,
                        .ratio = 1.0,
                        .cap = (std::numeric_limits<int>::max)()};
    EXPECT_EQ(refined(b, x, high).outcome, Outcome::Converged);
}

TEST_F(RefineTest, AtRatio)
{
    factored(perturbed(matrix()));
    const Block b = right(1);
    Block x = b;
    solver_->solve(Part::All, x, timing_);
    const Real now = measured(b, x).worst();
    Block once = x;
    const Real next = refined(b, once, capped(1)).backward.worst();
    Settings settings = defaults_;
    settings.ratio = ratio_of(next, now);
    ASSERT_TRUE(identical(settings.ratio * now, next));
    const Refinement result = refined(b, x, settings);
    EXPECT_GE(result.steps, 2);
}

TEST_F(RefineTest, SlowTarget)
{
    factored(perturbed(matrix()));
    const Block b = right(1);
    Block x = b;
    solver_->solve(Part::All, x, timing_);
    Block once = x;
    Settings settings = defaults_;
    settings.target = refined(b, once, capped(1)).backward.worst();
    settings.ratio = 0.0;
    const Refinement result = refined(b, x, settings);
    EXPECT_EQ(result.outcome, Outcome::Converged);
    EXPECT_EQ(result.steps, 1);
}

TEST_F(RefineTest, NoColumns)
{
    factored(matrix());
    const Block b(size(), 0);
    Block x(size(), 0);
    classic_.prepare(size(), 0);
    EXPECT_TRUE(classic_.refine(Symmetric(matrix()), *solver_, b, x, defaults_, timing_).empty());
}

TEST_F(RefineTest, BadSettings)
{
    factored(matrix());
    Settings settings = defaults_;
    settings.target = -1.0;
    EXPECT_EQ(refused(settings),
              "invalid argument: refining: la_refinetol is -1, outside [0, inf]");
    settings.target = kNan;
    EXPECT_EQ(refused(settings),
              "invalid argument: refining: la_refinetol is nan, outside [0, inf]");
    settings = defaults_;
    settings.ratio = 1.5;
    EXPECT_EQ(refused(settings),
              "invalid argument: refining: la_refineratio is 1.5, outside [0, 1]");
    settings.ratio = -0.5;
    EXPECT_EQ(refused(settings),
              "invalid argument: refining: la_refineratio is -0.5, outside [0, 1]");
    settings = capped(-1);
    EXPECT_EQ(refused(settings),
              "invalid argument: refining: la_refinecap is -1, outside [0, 2147483647]");
}

TEST_F(RefineTest, BadShape)
{
    factored(matrix());
    const Block b = right(2);
    Block x = filled(size(), 2, 1.0);
    Block narrow = filled(size(), 1, 1.0);
    Block short_x = filled(size() - 1, 2, 1.0);
    const Symmetric a(matrix());
    classic_.prepare(size(), 1);
    EXPECT_EQ(refusal([&] { classic_.refine(a, *solver_, b, x, defaults_, timing_); }),
              "invalid argument: refining: b is 20 by 2, prepared for 20 by at most 1");
    classic_.prepare(size(), 2);
    EXPECT_EQ(refusal([&] { classic_.refine(a, *solver_, b, narrow, defaults_, timing_); }),
              "invalid argument: refining: columns of x and b are 1 and 2");
    EXPECT_EQ(refusal([&] { classic_.refine(a, *solver_, b, short_x, defaults_, timing_); }),
              "invalid argument: refining: x is 19 by 2, prepared for 20 by at most 2");
    EXPECT_EQ(refusal([&] { classic_.prepare(size(), -1); }),
              "invalid argument: refining: columns -1 is negative");
    Unrefined fresh;
    EXPECT_EQ(refusal([&] { fresh.refine(a, *solver_, b, x, defaults_, timing_); }),
              "invalid argument: refining: b is 20 by 2, prepared for 0 by at most 0");
}

TEST_F(RefineTest, NotFinite)
{
    factored(matrix());
    for (const Real bad : {kInfinity, kNan})
    {
        Block b = right(1);
        Block x = filled(size(), 1, 1.0);
        b.at(2, 0) = bad;
        EXPECT_EQ(refusal([&] { refined(b, x, defaults_); }),
                  "invalid argument: refining: b entry 2 is not finite");
        b = right(1);
        x.at(3, 0) = bad;
        EXPECT_EQ(refusal([&] { refined(b, x, defaults_); }),
                  "invalid argument: refining: x entry 3 is not finite");
    }
    const Matrix broken = assemble(2, {{0, 0, kInfinity}, {1, 1, 1.0}});
    Block b = filled(2, 1, 1.0);
    Block x = filled(2, 1, 1.0);
    classic_.prepare(2, 1);
    EXPECT_EQ(
        refusal([&] { classic_.refine(Symmetric(broken), *solver_, b, x, defaults_, timing_); }),
        "invalid argument: refining: row 0 of the operator is not finite");
}

class RefiningTest : public Contract<Refining, linalg_env>
{
};

TEST_P(RefiningTest, Contract)
{
    const auto brick = made();
    const System system = indefinite(9, {.primal = 10, .dual = 4, .links = 2});
    const auto solver = env_->registry().make<LinearSolver>("lapack", Lookup(env_->options()));
    TimingTree tree;
    const Timing timing{env_->stream(), tree};
    solver->analyse(system.matrix.pattern(), {}, timing);
    solver->factor(perturbed(system.matrix).values(), timing);
    const Index n = system.matrix.pattern().size();
    Block b = filled(n, 3, 1.0);
    Block x = filled(n, 3, 0.0);
    const Settings settings = settings_of(Lookup(env_->options()));
    brick->prepare(n, 4);
    const std::span<const Refinement> results =
        brick->refine(Symmetric(system.matrix), *solver, b, x, settings, timing);
    ASSERT_EQ(results.size(), 3U);
    for (const Refinement &result : results)
    {
        EXPECT_GE(result.steps, 0);
        EXPECT_LE(result.steps, settings.cap);
        EXPECT_GE(result.backward.omega1, 0.0);
        EXPECT_GE(result.backward.omega2, 0.0);
    }
    brick->prepare(n, 1, settings.cap);
    const std::vector<Real> none(to_size(n), 0.0);
    const Refinement settled = brick->settle(Symmetric(system.matrix),
                                             *solver,
                                             b.column(0),
                                             {.floor = none, .share = none},
                                             x.column(0),
                                             settings,
                                             timing);
    EXPECT_LE(settled.steps, settings.cap);
    if (settled.outcome == Outcome::Converged)
    {
        EXPECT_LE(settled.backward.worst(), settings.target);
    }
}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         RefiningTest,
                         testing::ValuesIn(registered<Refining, linalg_env>()),
                         brick_name);

TEST(RefinementTest, Listed)
{
    EXPECT_EQ((registered<Refining, linalg_env>()), (std::vector<std::string>{"none", "classic"}));
}

TEST(RefinementTest, Owned)
{
    const auto env = linalg_env();
    EXPECT_TRUE(env->registry().options<Refining>("none").empty());
    EXPECT_TRUE(env->registry().options<Refining>("classic").empty());
}

TEST(RefinementTest, Selected)
{
    const auto env = linalg_env();
    const auto chosen = env->registry().select<Refining>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Classic *>(chosen.get()), nullptr);
    env->options().set_string(Option::LinalgRefine, "none");
    const auto other = env->registry().select<Refining>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Unrefined *>(other.get()), nullptr);
}
