#include "linalg/refine/classic.hpp"
#include "linalg/refine/none.hpp"
#include "linalg/refine/refine.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::identical;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::linalg::Block;
using biyos::linalg::Classic;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Part;
using biyos::linalg::Refinement;
using biyos::linalg::Refining;
using biyos::linalg::settings_of;
using biyos::linalg::Symmetric;
using biyos::linalg::Unrefined;
using biyos::test::assemble;
using biyos::test::Entry;
using biyos::test::linalg_env;
using biyos::test::refusal;

using Outcome = Refinement::Outcome;
using Settings = Refining::Settings;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kShift = 1e-8;
constexpr Real kWeak = 1e-5;
constexpr Real kHalfDigits = 0x1p-26;

Matrix system_of(Real eta, Real shift)
{
    return assemble(4,
                    {{0, 0, 1.0},
                     {1, 1, 1.0},
                     {2, 0, 1.0},
                     {3, 0, 1.0},
                     {3, 1, eta},
                     {2, 2, -shift},
                     {3, 3, -shift}});
}

std::vector<Entry> pair_of(Index first, Real shift)
{
    return {{first, first, 1.0},
            {first + 1, first, 1.0},
            {first + 2, first, 1.0},
            {first + 1, first + 1, -shift},
            {first + 2, first + 2, -shift}};
}

Matrix twins(Real shift)
{
    std::vector<Entry> entries = pair_of(0, shift);
    const std::vector<Entry> second = pair_of(3, shift);
    entries.insert(entries.end(), second.begin(), second.end());
    return assemble(6, entries);
}

Matrix lone(Real shift)
{
    return assemble(4, {{0, 0, 1.0}, {1, 1, 1.0}, {2, 0, 1.0}, {2, 2, -shift}, {3, 3, -shift}});
}

struct Plain
{
    void solve(Block &, Timing) {}
};

Matrix ladder(Index size)
{
    std::vector<Entry> entries;
    for (Index k = 0; k < size; ++k)
    {
        entries.push_back({k, k, static_cast<Real>(k + 1)});
    }
    return assemble(size, entries);
}

class SettleTest : public testing::Test
{
  protected:
    void shifted(Real eta, Real shift = kShift)
    {
        matrix_ = system_of(eta, 0.0);
        solver_->analyse(matrix_.pattern(), {}, timing_);
        solver_->factor(system_of(eta, shift).values(), timing_);
    }

    void start(Real second)
    {
        b_ = {0.0, 0.0, 1.0, second};
        Block block(4, 1);
        std::ranges::copy(b_, block.values().begin());
        solver_->solve(Part::All, block, timing_);
        x_.assign(block.values().begin(), block.values().end());
        floor_.assign(4, 0.0);
        share_.assign(4, 0.0);
    }

    template <typename S> Refinement settle(Refining &brick, S &solver, const Settings &settings)
    {
        brick.prepare(matrix_.pattern().size(), 1, settings.cap);
        return brick
            .settle(Symmetric(matrix_), solver, b_, {floor_, share_}, x_, settings, timing_);
    }

    Refinement settle(Refining &brick) { return settle(brick, *solver_, defaults_); }

    Refinement settle() { return settle(classic_); }

    Refinement refine(Refining &brick, std::vector<Real> &x)
    {
        Block b(4, 1);
        Block block(4, 1);
        std::ranges::copy(b_, b.values().begin());
        std::ranges::copy(x, block.values().begin());
        brick.prepare(4, 1);
        const Refinement result =
            brick.refine(Symmetric(matrix_), *solver_, b, block, defaults_, timing_)[0];
        std::ranges::copy(block.values(), x.begin());
        return result;
    }

    std::string refused(Index size)
    {
        classic_.prepare(size, 1, 1);
        const Symmetric a(matrix_);
        return refusal(
            [&] { classic_.settle(a, *solver_, b_, {floor_, share_}, x_, defaults_, timing_); });
    }

    Settings capped(int cap) const
    {
        Settings settings = defaults_;
        settings.cap = cap;
        return settings;
    }

    std::unique_ptr<Env> env_ = linalg_env();
    TimingTree tree_;
    Timing timing_{env_->stream(), tree_};
    std::unique_ptr<LinearSolver> solver_ =
        env_->registry().make<LinearSolver>("lapack", Lookup(env_->options()));
    Settings defaults_ = settings_of(Lookup(env_->options()));
    Matrix matrix_ = system_of(0.0, 0.0);
    std::vector<Real> b_;
    std::vector<Real> floor_;
    std::vector<Real> share_;
    std::vector<Real> x_;
    Classic classic_;
    Unrefined unrefined_;
    Plain plain_;
};

}

TEST_F(SettleTest, Weak)
{
    shifted(kWeak);
    start(1.0 + kWeak);
    std::vector<Real> x = x_;
    const Refinement before = refine(classic_, x);
    EXPECT_EQ(before.outcome, Outcome::Stalled);
    EXPECT_NEAR(before.backward.worst(), 2.5e-6, 1e-7);
    const Refinement result = settle();
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_GT(result.steps, 0);
    EXPECT_LE(result.backward.worst(), kHalfDigits);
    EXPECT_NEAR(x_[0], 1.0, 2.0 * kHalfDigits);
    EXPECT_NEAR(x_[1], 1.0, 2.0 * kHalfDigits / kWeak);
}

TEST_F(SettleTest, Dependent)
{
    shifted(0.0);
    start(1.0);
    const std::vector<Real> x = x_;
    const Refinement result = settle();
    EXPECT_NE(result.outcome, Outcome::Refused);
    EXPECT_EQ(result.steps, 0);
    EXPECT_TRUE(std::ranges::equal(x_, x, identical));
}

TEST_F(SettleTest, Corrected)
{
    shifted(1e-3);
    start(1.0 + 1e-3);
    floor_ = {0.0, 0.0, 1e-6, 1e-6};
    std::vector<Real> x = x_;
    EXPECT_GT(refine(classic_, x).steps, 1);
    const Refinement result = settle();
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_EQ(result.steps, 1);
    EXPECT_GT(result.backward.worst(), defaults_.target);
}

TEST_F(SettleTest, Settled)
{
    shifted(0.0, 1e-3);
    start(1.0 + 1e-9);
    const Refinement result = settle();
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_GT(result.steps, 0);
    EXPECT_GE(result.backward.worst(), 2.4e-10);
    EXPECT_LE(result.backward.worst(), kHalfDigits);
}

TEST_F(SettleTest, Refused)
{
    shifted(0.0);
    for (const Real second : {1.0 + 1e-6, 2.0})
    {
        start(second);
        std::vector<Real> x = x_;
        EXPECT_EQ(refine(classic_, x).outcome, Outcome::Stalled);
        const Refinement result = settle();
        EXPECT_EQ(result.outcome, Outcome::Refused);
        const Refinement kept = refine(unrefined_, x_);
        EXPECT_TRUE(identical(result.backward.worst(), kept.backward.worst()));
    }
}

TEST_F(SettleTest, Noisy)
{
    for (const Real eta : {0.0, kWeak})
    {
        shifted(eta);
        start(1.0 + 1e-6);
        floor_ = {0.0, 0.0, 1e-5, 1e-5};
        const std::vector<Real> x = x_;
        const Refinement result = settle();
        EXPECT_EQ(result.outcome, Outcome::Stalled);
        EXPECT_EQ(result.steps, 0);
        EXPECT_NEAR(result.backward.worst(), 2.5e-7, 1e-8);
        EXPECT_TRUE(std::ranges::equal(x_, x, identical));
    }
}

TEST_F(SettleTest, Elsewhere)
{
    shifted(0.0);
    start(1.0 + 1e-6);
    floor_[0] = 1.0;
    EXPECT_EQ(settle().outcome, Outcome::Refused);
    shifted(kWeak);
    start(1.0 + kWeak);
    floor_[0] = 1.0;
    const Refinement result = settle();
    EXPECT_NE(result.outcome, Outcome::Refused);
    EXPECT_GT(result.steps, 0);
    EXPECT_NEAR(x_[1], 1.0, 1e-9);
}

TEST_F(SettleTest, Drowned)
{
    matrix_ = twins(0.0);
    solver_->analyse(matrix_.pattern(), {}, timing_);
    solver_->factor(twins(kShift).values(), timing_);
    b_ = {0.0, 1.0, 1.0 + 1e-9, 0.0, 1e-14, 2e-14};
    x_.assign(6, 0.0);
    share_.assign(6, 0.0);
    floor_ = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    EXPECT_EQ(settle().outcome, Outcome::Refused);
    x_.assign(6, 0.0);
    floor_ = {0.0, 0.0, 0.0, 0.0, 1e-14, 1e-14};
    const Refinement result = settle();
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_NEAR(x_[0], 1.0, 2.0 * kShift);
}

TEST_F(SettleTest, Single)
{
    matrix_ = lone(0.0);
    solver_->analyse(matrix_.pattern(), {}, timing_);
    solver_->factor(lone(kShift).values(), timing_);
    start(9e-7);
    share_ = {0.0, 0.0, 1e-6, 1e-6};
    const Refinement result = settle();
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_EQ(result.steps, 0);
    share_ = {0.0, 0.0, 8e-7, 8e-7};
    EXPECT_EQ(settle().outcome, Outcome::Refused);
    share_ = {0.0, 0.0, 1e-6, 0.0};
    EXPECT_EQ(settle().outcome, Outcome::Refused);
}

TEST_F(SettleTest, Spread)
{
    shifted(0.0);
    start(1.0 + 1e-6);
    share_ = {0.0, 0.0, 2e-6, 2e-6};
    const Refinement result = settle();
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_EQ(result.steps, 0);
    share_ = {0.0, 0.0, 8e-7, 8e-7};
    EXPECT_EQ(settle().outcome, Outcome::Refused);
}

TEST_F(SettleTest, Unknown)
{
    shifted(0.0);
    for (const Real leeway : {kInfinity, kNan})
    {
        for (const std::size_t row : {0U, 2U, 3U})
        {
            start(1.0 + 1e-6);
            floor_[row] = leeway;
            share_[row] = leeway;
            EXPECT_EQ(settle().outcome, Outcome::Refused);
        }
    }
}

TEST_F(SettleTest, Unrefined)
{
    shifted(kWeak);
    start(1.0 + kWeak);
    const std::vector<Real> x = x_;
    const Refinement result = settle(unrefined_);
    EXPECT_EQ(result.outcome, Outcome::Refused);
    EXPECT_EQ(result.steps, 0);
    EXPECT_TRUE(std::ranges::equal(x_, x, identical));
    x_ = {1.0, 1.0, 1.0 / kWeak - 1.0, -1.0 / kWeak};
    EXPECT_EQ(settle(unrefined_).outcome, Outcome::Converged);
}

TEST_F(SettleTest, NoSteps)
{
    shifted(0.0);
    start(1.0 + 1e-9);
    const Refinement taken = settle(classic_, *solver_, capped(0));
    EXPECT_EQ(taken.outcome, Outcome::Stalled);
    EXPECT_EQ(taken.steps, 0);
    start(1.0 + 1e-6);
    EXPECT_EQ(settle(classic_, *solver_, capped(0)).outcome, Outcome::Refused);
}

TEST_F(SettleTest, Unreserved)
{
    shifted(kWeak);
    start(1.0 + kWeak);
    classic_.prepare(4, 1);
    const Refinement result =
        classic_.settle(Symmetric(matrix_), *solver_, b_, {floor_, share_}, x_, defaults_, timing_);
    EXPECT_EQ(result.outcome, Outcome::Refused);
    EXPECT_EQ(result.steps, 1);
}

TEST_F(SettleTest, Restarted)
{
    matrix_ = ladder(40);
    b_.assign(40, 1.0);
    floor_.assign(40, 0.0);
    share_.assign(40, 0.0);
    x_.assign(40, 0.0);
    const Refinement first = settle(classic_, plain_, capped(30));
    EXPECT_EQ(first.outcome, Outcome::Refused);
    EXPECT_EQ(first.steps, 30);
    x_.assign(40, 0.0);
    const Refinement result = settle(classic_, plain_, capped(300));
    EXPECT_NE(result.outcome, Outcome::Refused);
    EXPECT_GT(result.steps, 30);
    EXPECT_LE(result.steps, 300);
    EXPECT_LE(result.backward.worst(), kHalfDigits);
}

TEST_F(SettleTest, Sufficient)
{
    matrix_ = assemble(3, {{0, 0, 1.0}, {1, 1, 3.0}, {2, 2, 3.0 + 1e-9}});
    b_.assign(3, 1.0);
    floor_.assign(3, 0.0);
    share_.assign(3, 0.0);
    x_.assign(3, 0.0);
    const Refinement result = settle(classic_, plain_, defaults_);
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_EQ(result.steps, 2);
    EXPECT_LE(result.backward.worst(), kHalfDigits);
}

TEST_F(SettleTest, Accepted)
{
    matrix_ = ladder(40);
    b_.assign(40, 0.9);
    b_.back() = 1000.0;
    floor_.assign(40, 1.0);
    share_.assign(40, 0.0);
    x_.assign(40, 0.0);
    const Refinement result = settle(classic_, plain_, defaults_);
    EXPECT_EQ(result.outcome, Outcome::Stalled);
    EXPECT_EQ(result.steps, 1);
    EXPECT_NEAR(x_.back(), 25.0, 1e-3);
    EXPECT_NEAR(x_.front(), 0.9 / 40.0, 1e-6);
}

TEST_F(SettleTest, Overflow)
{
    matrix_ = assemble(2, {{0, 0, 1e200}, {1, 1, 1.0}});
    b_ = {1.0, 1.0};
    floor_ = {0.0, 0.0};
    share_ = {0.0, 0.0};
    x_ = {1e200, 1.0};
    EXPECT_EQ(settle(classic_, plain_, defaults_).outcome, Outcome::Refused);
}

TEST_F(SettleTest, Sizes)
{
    matrix_ = assemble(0, {});
    const Refinement none = settle(classic_, plain_, defaults_);
    EXPECT_EQ(none.outcome, Outcome::Converged);
    EXPECT_EQ(none.steps, 0);
    matrix_ = assemble(1, {{0, 0, -4.0}});
    b_ = {1.0};
    floor_ = {0.0};
    share_ = {0.0};
    x_ = {0.0};
    const Refinement one = settle(classic_, plain_, defaults_);
    EXPECT_EQ(one.outcome, Outcome::Converged);
    EXPECT_EQ(one.steps, 1);
    EXPECT_TRUE(identical(x_[0], -0.25));
}

TEST_F(SettleTest, BadShape)
{
    shifted(0.0);
    start(1.0);
    EXPECT_EQ(refused(3), "invalid argument: refining: b has 4 entries, prepared for 3");
    floor_.pop_back();
    EXPECT_EQ(refused(4), "invalid argument: refining: floor has 3 entries, prepared for 4");
    floor_.push_back(0.0);
    share_.pop_back();
    EXPECT_EQ(refused(4), "invalid argument: refining: share has 3 entries, prepared for 4");
    share_.push_back(0.0);
    x_.pop_back();
    EXPECT_EQ(refused(4), "invalid argument: refining: x has 3 entries, prepared for 4");
    EXPECT_EQ(refusal([&] { classic_.prepare(4, 1, -1); }),
              "invalid argument: refining: steps -1 is negative");
}

TEST_F(SettleTest, NotFinite)
{
    shifted(0.0);
    start(1.0);
    x_[3] = kInfinity;
    EXPECT_EQ(refused(4), "invalid argument: refining: x entry 3 is not finite");
    b_[2] = kNan;
    EXPECT_EQ(refused(4), "invalid argument: refining: b entry 2 is not finite");
}

TEST_F(SettleTest, Timed)
{
    shifted(kWeak);
    start(1.0 + kWeak);
    settle();
    const auto named = [](const TimingTree::Node &node) { return node.name == "krylov"; };
    EXPECT_EQ(std::ranges::count_if(tree_.nodes(), named), 1);
}
