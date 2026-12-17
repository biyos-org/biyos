#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <array>

namespace
{

using biyos::Env;
using biyos::identical;
using biyos::Lookup;
using biyos::Model;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::presolve::Engine;
using biyos::presolve::Multipliers;
using biyos::presolve::Reduction;
using biyos::test::column;
using biyos::test::Line;
using biyos::test::model_of;

Model fixed_row()
{
    const std::array columns{column(1.0, 1.0), column(2.0, 2.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = 3.0,
             .upper = 3.0}};
    return model_of(columns, lines);
}

class EngineTest : public testing::Test
{
  protected:
    EngineTest() { biyos::solver::add_bricks(env_.registry(), env_.pool()); }

    Engine made() { return Engine(env_.registry(), Lookup(env_.options())); }

    Reduction reduced(Engine &engine, const Model &model)
    {
        TimingTree tree;
        return engine.reduce(model, Timing{env_.stream(), tree});
    }

    Env env_;
};

}

TEST_F(EngineTest, Untouched)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, fixed_row());
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.rows.row(0).kept);
    EXPECT_FALSE(reduction.rows.column(0).booked);
}

TEST_F(EngineTest, PostsolveUntouched)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, fixed_row());
    std::array<Real, 1> lambda{2.0};
    std::array<Real, 2> z{0.5, -0.5};
    engine.forward(reduction, Multipliers{.rows = lambda, .bounds = z});
    engine.undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 2.0));
    EXPECT_TRUE(identical(z[0], 0.5));
    EXPECT_TRUE(identical(z[1], -0.5));
}
