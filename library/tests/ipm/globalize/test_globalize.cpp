#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/globalize/unguarded.hpp"
#include "ipm/step/step.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Real;
using biyos::TimingTree;
using biyos::ipm::Acceptance;
using biyos::ipm::Accepted;
using biyos::ipm::Corrected;
using biyos::ipm::Lengths;
using biyos::ipm::Measures;
using biyos::ipm::Slope;
using biyos::ipm::Trial;
using biyos::ipm::Unguarded;
using biyos::test::failure;
using biyos::test::Spans;
using biyos::test::spans;

class Untouched final : public Trial
{
  public:
    Measures current(Real) override
    {
        ADD_FAILURE();
        return {};
    }
    Slope slope() override
    {
        ADD_FAILURE();
        return {};
    }
    Real unmoved() override
    {
        ADD_FAILURE();
        return 0.0;
    }
    Real price() override
    {
        ADD_FAILURE();
        return 0.0;
    }
    Measures at(Real) override
    {
        ADD_FAILURE();
        return {};
    }
    Corrected correct(Real, Real) override
    {
        ADD_FAILURE();
        return {};
    }
};

class Listed final : public Trial
{
  public:
    explicit Listed(std::vector<Measures> answers) : answers_(std::move(answers)) {}

    Measures current(Real) override
    {
        ADD_FAILURE();
        return {};
    }
    Slope slope() override
    {
        ADD_FAILURE();
        return {};
    }
    Real unmoved() override
    {
        ADD_FAILURE();
        return 0.0;
    }
    Real price() override
    {
        ADD_FAILURE();
        return 0.0;
    }
    Measures at(Real alpha) override
    {
        alphas.push_back(alpha);
        return answers_[(std::min)(alphas.size(), answers_.size()) - 1];
    }
    Corrected correct(Real, Real) override
    {
        ADD_FAILURE();
        return {};
    }

    std::vector<Real> alphas;

  private:
    std::vector<Measures> answers_;
};

constexpr Real kInf = std::numeric_limits<Real>::infinity();
constexpr Measures kFinite{.theta = 1.0, .objective = 2.0, .barrier = 3.0};
constexpr Measures kOverflow{.theta = kInf, .objective = kInf, .barrier = kInf};

std::optional<Accepted> unguarded(Listed &trial, Lengths lengths)
{
    Env env;
    TimingTree tree;
    Unguarded none;
    none.prepare({.iterations = 1, .unit = 1.0});
    return none.accept(trial, lengths, 0.1, {env.stream(), tree});
}

}

TEST(GlobalizationTest, Unguarded)
{
    Env env;
    TimingTree tree;
    Listed trial({kFinite});
    Unguarded none;
    none.prepare({.iterations = 1, .unit = 1.0});
    const std::optional<Accepted> accepted =
        none.accept(trial, {.primal = 0.5, .dual = 0.25}, 0.1, {env.stream(), tree});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->lengths.primal, 0.5);
    EXPECT_EQ(accepted->lengths.dual, 0.25);
    EXPECT_EQ(accepted->trials, 1);
    EXPECT_EQ(accepted->kind, Acceptance::None);
    EXPECT_EQ(trial.alphas, (std::vector<Real>{0.5}));
    EXPECT_EQ(spans(tree, TimingTree::kNone), (Spans{{"globalize", 1}}));
}

TEST(GlobalizationTest, Backoff)
{
    Listed trial({kOverflow, kOverflow, kFinite});
    const std::optional<Accepted> accepted = unguarded(trial, {.primal = 1.0, .dual = 0.25});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->lengths.primal, 0.25);
    EXPECT_EQ(accepted->lengths.dual, 0.25);
    EXPECT_EQ(accepted->trials, 3);
    EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0, 0.5, 0.25}));
}

TEST(GlobalizationTest, Exhausted)
{
    Listed trial({kOverflow});
    EXPECT_FALSE(unguarded(trial, {.primal = 1.0, .dual = 0.25}).has_value());
    ASSERT_EQ(trial.alphas.size(), std::size_t{std::numeric_limits<Real>::digits});
    EXPECT_EQ(trial.alphas.back(), std::numeric_limits<Real>::epsilon());
}

TEST(GlobalizationTest, Barrier)
{
    Listed trial({{.theta = 1.0, .objective = 2.0, .barrier = kInf}});
    const std::optional<Accepted> accepted = unguarded(trial, {.primal = 1.0, .dual = 0.25});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->lengths.primal, 1.0);
}

TEST(GlobalizationTest, Values)
{
    Listed trial({{.theta = 1.0, .objective = kInf, .barrier = 3.0},
                  {.theta = kInf, .objective = 2.0, .barrier = 3.0}});
    const std::optional<Accepted> accepted = unguarded(trial, {.primal = 1.0, .dual = 0.25});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->lengths.primal, 0.5);
}

TEST(GlobalizationTest, Standstill)
{
    Listed taken({kFinite});
    const std::optional<Accepted> accepted = unguarded(taken, {.primal = 0.0, .dual = 0.25});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->lengths.primal, 0.0);
    Listed refused({kOverflow});
    EXPECT_FALSE(unguarded(refused, {.primal = 0.0, .dual = 0.25}).has_value());
    EXPECT_EQ(refused.alphas, (std::vector<Real>{0.0}));
}

TEST(GlobalizationTest, Unprepared)
{
    Env env;
    TimingTree tree;
    Untouched trial;
    Unguarded none;
    EXPECT_EQ(failure([&] { none.accept(trial, {}, 0.1, {env.stream(), tree}); }),
              "internal error: globalize: accept before prepare");
    EXPECT_EQ(failure([&] { none.reset(); }), "internal error: globalize: reset before prepare");
    EXPECT_EQ(failure([&] { static_cast<void>(none.acceptable({}, 0.1)); }),
              "internal error: globalize: acceptable before prepare");
    EXPECT_EQ(failure([&] { none.augment({}); }),
              "internal error: globalize: augment before prepare");
}

TEST(GlobalizationTest, Open)
{
    Unguarded none;
    none.prepare({.iterations = 1, .unit = 1.0});
    const Measures held{.theta = 1.0, .objective = 2.0, .barrier = 3.0};
    none.augment(held);
    EXPECT_TRUE(none.acceptable(held, 0.1));
    EXPECT_TRUE(none.acceptable({.theta = 1e300, .objective = 1e300, .barrier = 0.0}, 0.1));
}

TEST(GlobalizationTest, Names)
{
    EXPECT_EQ(name_of(Acceptance::None), "none");
    EXPECT_EQ(name_of(Acceptance::Objective), "objective");
    EXPECT_EQ(name_of(Acceptance::Feasibility), "feasibility");
    EXPECT_EQ(name_of(Acceptance::Equal), "equal");
}
