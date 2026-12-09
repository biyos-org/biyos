#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/globalize/unguarded.hpp"
#include "ipm/step/step.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

#include <optional>

namespace
{

using biyos::Env;
using biyos::Real;
using biyos::TimingTree;
using biyos::ipm::Acceptance;
using biyos::ipm::Accepted;
using biyos::ipm::Corrected;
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
    Measures current() override
    {
        ADD_FAILURE();
        return {};
    }
    Slope slope() override
    {
        ADD_FAILURE();
        return {};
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

}

TEST(GlobalizationTest, Unguarded)
{
    Env env;
    TimingTree tree;
    Untouched trial;
    Unguarded none;
    none.prepare({.iterations = 1, .unit = 1.0});
    const std::optional<Accepted> accepted =
        none.accept(trial, {.primal = 0.5, .dual = 0.25}, 0.1, {env.stream(), tree});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->lengths.primal, 0.5);
    EXPECT_EQ(accepted->lengths.dual, 0.25);
    EXPECT_EQ(accepted->trials, 1);
    EXPECT_EQ(accepted->kind, Acceptance::None);
    EXPECT_EQ(spans(tree, TimingTree::kNone), (Spans{{"globalize", 1}}));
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
}
