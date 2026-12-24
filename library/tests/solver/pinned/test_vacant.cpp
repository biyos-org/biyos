#include "adapted.hpp"
#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "equilibrium.hpp"
#include "expr/analysis/intervals/reading.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "ipm/form/problem.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/ranges.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Evaluation;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Reading;
using biyos::Real;
using biyos::shifted;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::solver::Ranges;
using biyos::solver::vacant;
using biyos::solver::nlp::Problem;
using biyos::test::above;
using biyos::test::adapted;
using biyos::test::below;
using biyos::test::Equilibrium;
using biyos::test::Row;
using biyos::test::saddle;
using biyos::test::separable;
using biyos::test::shaped;
using biyos::test::sum;
using biyos::test::weighted;

constexpr Real kNaN = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kLargest = (std::numeric_limits<Real>::max)();
constexpr Real kLeast = std::numeric_limits<Real>::denorm_min();

struct Box
{
    std::vector<Real> lower;
    std::vector<Real> upper;
};

const Box kUnit{.lower = {0.0, 0.0}, .upper = {1.0, 1.0}};
const Box kOpen{.lower = {0.0, 0.0}, .upper = {kInfinity, 1.0}};
const Box kCorner{.lower = {1.0, 0.0}, .upper = {1.0, 0.0}};
const Box kWhole{.lower = {-kInfinity, -kInfinity}, .upper = {kInfinity, kInfinity}};

std::vector<bool> vacancies(const Model &model,
                            const std::vector<Box> &boxes,
                            Reading reading = Reading::Exact)
{
    Env env;
    const Lookup lookup(env.options());
    Evaluation evaluation(model, env.stream(), env.pool());
    const Problem problem = adapted(model, evaluation, lookup);
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Ranges ranges(model, reading);
    std::vector<bool> found;
    for (const Box &box : boxes)
    {
        const biyos::ipm::Bounds bounds{.lower = box.lower,
                                        .upper = box.upper,
                                        .own = problem.variable_bounds().own};
        found.push_back(vacant(problem, bounds, ranges, Tolerances(lookup), timing));
    }
    return found;
}

bool vacant_at(const Model &model, const Box &box)
{
    return vacancies(model, {box}).front();
}

bool vacant_typed(const Model &model, const Box &box)
{
    return vacancies(model, {box}, Reading::Typed).front();
}

bool vacant_typed(const Row &row, const Box &box)
{
    return vacant_typed(model_of(sum({row})), box);
}

bool vacant_at(const std::vector<Row> &rows, const Box &box)
{
    return vacant_at(model_of(sum(rows)), box);
}

Row weighing(const std::vector<Real> &linear, Real lower, Real upper)
{
    return {.function = weighted(linear), .lower = lower, .upper = upper};
}

Model covered(Real upper)
{
    Model model = biyos::test::punctured(nullptr);
    biyos::test::add_objective(model, 0, biyos::ObjectiveSense::Minimize);
    model.add_constraints(
        std::array{biyos::Constraint{.function = 0, .lower = -kInfinity, .upper = upper}});
    return model;
}

}

TEST(VacantTest, Sides)
{
    EXPECT_FALSE(vacant_at({above(2.0)}, kUnit));
    EXPECT_FALSE(vacant_at({below(0.0)}, kUnit));
    EXPECT_TRUE(vacant_at({above(2.0 + 1e-12)}, kUnit));
    EXPECT_TRUE(vacant_at({below(-kLeast)}, kUnit));
    EXPECT_TRUE(vacant_at({below(3.0), above(-1.0), above(3.0)}, kUnit));
}

TEST(VacantTest, Rounding)
{
    const Box point{.lower = {0.1, 0.2}, .upper = {0.1, 0.2}};
    EXPECT_FALSE(vacant_at({below(0.3)}, point));
    EXPECT_TRUE(vacant_at({below(std::nextafter(0.3, 0.0))}, point));
}

TEST(VacantTest, Typed)
{
    const Row computed = weighing({0.3, 0.0}, 0.1 * 3.0, kInfinity);
    EXPECT_TRUE(vacant_at({computed}, kCorner));
    EXPECT_FALSE(vacant_typed(computed, kCorner));
}

TEST(VacantTest, Reach)
{
    const Row met = weighing({0.3, 0.0}, shifted(0.3, 2), kInfinity);
    const Row missed = weighing({0.3, 0.0}, shifted(0.3, 3), kInfinity);
    EXPECT_FALSE(vacant_typed(met, kCorner));
    EXPECT_TRUE(vacant_typed(missed, kCorner));
    EXPECT_FALSE(vacant_typed(weighing({0.3, 0.0}, -kInfinity, shifted(0.3, -2)), kCorner));
    EXPECT_TRUE(vacant_typed(weighing({0.3, 0.0}, -kInfinity, shifted(0.3, -3)), kCorner));
}

TEST(VacantTest, Parts)
{
    const Real side = shifted(0.3, -2);
    const Row constant{.function = {.constant = 0.3}, .lower = -kInfinity, .upper = side};
    const Row square{.function = separable({0.0, 0.0}, {0.3, 0.0}),
                     .lower = -kInfinity,
                     .upper = side};
    for (const Row &row : {constant, square})
    {
        EXPECT_TRUE(vacant_at({row}, kCorner));
        EXPECT_FALSE(vacant_typed(row, kCorner));
    }
}

TEST(VacantTest, Exponent)
{
    constexpr Real kFar = 1e150;
    constexpr Real kPower = 1.7;
    const Box far{.lower = {kFar}, .upper = {kFar}};
    const Real side = shifted(std::pow(kFar, kPower), -400);
    const Model power = shaped(BIYOS_OP_CPOW, kFar, side, {kPower});
    EXPECT_TRUE(vacant_at(power, far));
    EXPECT_FALSE(vacant_typed(power, far));
}

TEST(VacantTest, Allowed)
{
    constexpr Real kWeight = 1e-4;
    const Row short_side = weighing({kWeight, kWeight}, -kInfinity, 3.0 * kWeight - 1e-9);
    EXPECT_TRUE(vacant_at({short_side}, {.lower = {0.0, 3.0}, .upper = {0.0, 3.0}}));
    EXPECT_FALSE(vacant_at({short_side}, {.lower = {0.0, 2.0}, .upper = {0.0, 3.0}}));
}

TEST(VacantTest, Infinite)
{
    EXPECT_FALSE(vacant_at({above(5.0)}, kOpen));
    EXPECT_TRUE(vacant_at({below(-1.0)}, kOpen));
    EXPECT_FALSE(vacant_at({above(1e300), below(-1e300)}, kWhole));
    EXPECT_TRUE(vacant_at({weighing({0.0, 1.0}, 2.0, kInfinity)}, kOpen));
    EXPECT_FALSE(vacant_at({weighing({0.0, 1.0}, -kInfinity, kInfinity)}, kOpen));
}

TEST(VacantTest, Overflow)
{
    const Box point{.lower = {1.0, 1.0}, .upper = {1.0, 1.0}};
    EXPECT_FALSE(vacant_at({weighing({kLargest, kLargest}, kLargest, kInfinity)}, point));
    EXPECT_TRUE(vacant_at({weighing({kLargest, kLargest}, -kInfinity, 1.0)}, point));
    EXPECT_FALSE(vacant_at({weighing({kLargest, -kLargest}, 0.0, 0.0)}, point));
}

TEST(VacantTest, Crossed)
{
    EXPECT_TRUE(vacant_at(std::vector<Row>{}, {.lower = {0.0, 1.0}, .upper = {0.0, 0.0}}));
    EXPECT_FALSE(vacant_at(std::vector<Row>{}, {.lower = {0.0, 1.0}, .upper = {-0.0, 1.0}}));
}

TEST(VacantTest, NotNumber)
{
    EXPECT_FALSE(vacant_at({above(5.0)}, {.lower = {kNaN, 0.0}, .upper = {1.0, 1.0}}));
    EXPECT_FALSE(vacant_at({above(5.0)}, {.lower = {0.0, 0.0}, .upper = {kNaN, 1.0}}));
}

TEST(VacantTest, Constant)
{
    const Row constant{.function = {.constant = 1.0}, .lower = -kInfinity, .upper = 0.5};
    EXPECT_TRUE(vacant_at(model_of(Equilibrium{.rows = {constant}}), {}));
    EXPECT_FALSE(vacant_at(model_of(Equilibrium{}), {}));
}

TEST(VacantTest, Quadratic)
{
    EXPECT_FALSE(vacant_at({saddle(1.0, kInfinity)}, kUnit));
    EXPECT_TRUE(vacant_at({saddle(1.5, kInfinity)}, kUnit));
    EXPECT_TRUE(vacant_at({saddle(-kInfinity, -1.5)}, kUnit));
}

TEST(VacantTest, Expression)
{
    const Box wide{.lower = {1.0}, .upper = {2.0}};
    EXPECT_TRUE(vacant_at(shaped(BIYOS_OP_LOG, 1.0, -1e-9), wide));
    EXPECT_FALSE(vacant_at(shaped(BIYOS_OP_LOG, 1.0, 0.0), wide));
    EXPECT_FALSE(vacant_at(shaped(BIYOS_OP_LOG, 1.0, 0.0), {.lower = {-2.0}, .upper = {-1.0}}));
}

TEST(VacantTest, Moved)
{
    const Box above_one{.lower = {1.0}, .upper = {2.0}};
    const Box around{.lower = {0.5}, .upper = {2.0}};
    EXPECT_EQ(vacancies(shaped(BIYOS_OP_LOG, 1.0, -1e-9), {above_one, around, above_one}),
              (std::vector<bool>{true, false, true}));
}

TEST(VacantTest, Callback)
{
    EXPECT_FALSE(vacant_at(covered(-1.0), {.lower = {0.0}, .upper = {1.0}}));
}
