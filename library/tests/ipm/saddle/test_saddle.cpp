#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/kkt/augmented.hpp"
#include "ipm/saddle/curvature.hpp"
#include "ipm/saddle/saddle.hpp"
#include "ipm/step/boundary.hpp"
#include "ipm/utils/trial.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Accepted;
using biyos::ipm::Augmented;
using biyos::ipm::Blocks;
using biyos::ipm::Boundary;
using biyos::ipm::Curvature;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Line;
using biyos::ipm::Loose;
using biyos::ipm::measure;
using biyos::ipm::Residuals;
using biyos::ipm::Saddle;
using biyos::ipm::Values;
using biyos::ipm::Violation;
using biyos::linalg::LinearSolver;
using biyos::linalg::Refining;
using biyos::test::Bound;
using biyos::test::Quadratic;
using biyos::test::Row;

using Reals = std::vector<Real>;

constexpr Real kMu = 1e-6;
constexpr Real kNear = 1e-9;
constexpr Real kClose = 1e-2;
constexpr Real kShift = 10.0;
constexpr Bound kFree{.lower = -kInfinity, .upper = kInfinity};

Reals diagonal(const Reals &curves)
{
    const std::size_t size = curves.size();
    Reals quadratic(size * size);
    for (std::size_t j = 0; j < size; ++j)
    {
        quadratic[j * size + j] = curves[j];
    }
    return quadratic;
}

Quadratic bowl(const Reals &curves, const std::vector<Row> &rows)
{
    const std::size_t size = curves.size();
    return {{.linear = Reals(size), .quadratic = diagonal(curves)},
            std::vector<Bound>(size, kFree),
            rows};
}

Quadratic free_bowl()
{
    return bowl({2.0, -1.0, -4.0}, {});
}

Quadratic held_bowl()
{
    const Row row{.function = {.linear = {0.0, 0.0, 1.0}, .quadratic = {}},
                  .bound = {.lower = 0.0, .upper = 0.0}};
    return bowl({2.0, -1.0, -4.0}, {row});
}

Quadratic convex_bowl()
{
    return bowl({2.0, 0.0, 1.0}, {});
}

template <int Sign> Quadratic capped_bowl()
{
    const Row row{.function = {.linear = Reals(2), .quadratic = diagonal({0.5 * Sign, 0.0})},
                  .bound = {.lower = -kInfinity, .upper = 1.0}};
    return bowl({-1.0, 2.0}, {row});
}

Quadratic flat_bowl()
{
    const Reals slope{0.1, 0.3, 0.7};
    Reals quadratic;
    for (const Real a : slope)
    {
        for (const Real b : slope)
        {
            quadratic.push_back(1e3 * a * b);
        }
    }
    return {{.linear = Reals(3), .quadratic = quadratic}, std::vector<Bound>(3, kFree), {}};
}

Quadratic circle()
{
    const Row row{.function = {.linear = {0.0}, .quadratic = {2.0}},
                  .bound = {.lower = 1.0, .upper = 1.0}};
    return bowl({0.0}, {row});
}

class Walled final : public Quadratic
{
  public:
    using Quadratic::Quadratic;

    void rows(std::span<const Real> x, std::span<Real> values) override
    {
        Quadratic::rows(x, values);
        values[0] = x[0] < 0.0 ? std::numeric_limits<Real>::quiet_NaN() : values[0];
    }
};

Walled walled(Bound bound)
{
    const Row row{.function = {.linear = {0.0}, .quadratic = {0.5}},
                  .bound = {.lower = -kInfinity, .upper = 1.0}};
    return {{.linear = {0.0}, .quadratic = {-1.0}},
            std::vector<Bound>{bound},
            std::vector<Row>{row}};
}

Walled walled_bowl()
{
    return walled({.lower = 0.0, .upper = kInfinity});
}

Walled open_bowl()
{
    return walled(kFree);
}

Quadratic boxed_bowl()
{
    return {{.linear = {0.0}, .quadratic = {-1.0}},
            std::vector<Bound>{{.lower = -1.0, .upper = 1.0}},
            {}};
}

Quadratic bent_bowl()
{
    const Row row{.function = {.linear = {0.0, 1.0}, .quadratic = diagonal({2.0, 2.0})},
                  .bound = {.lower = 0.0, .upper = 0.0}};
    return bowl({-2.0, 0.0}, {row});
}

template <int Side> Quadratic tilted_bowl()
{
    return {{.linear = {0.1 * Side}, .quadratic = {-1.0}}, std::vector<Bound>{kFree}, {}};
}

template <class Kind> struct Scene
{
    Scene(Kind (*make)(), Env &env, Timing timed, Real share = 0.0)
        : problem(make()), lookup(env.options()), timing(timed),
          form(Form::build(problem, lookup, timing)), tolerances(lookup),
          solver(env.registry().select<LinearSolver>(lookup)),
          kkt(env.registry().make<Refining>("classic", lookup),
              biyos::linalg::settings_of(lookup),
              tolerances)
    {
        kkt.prepare(form, blocks, *solver, timing);
        step.prepare(blocks);
        form.evaluate(iterate.x, values, timing);
        measure(form, blocks, values, iterate, kMu, residuals, timing);
        form.hessian(iterate.x, 1.0, Reals(iterate.lambda.size()), hessian, timing);
        kkt.assemble(iterate, values, hessian, {.w = kShift, .c = share}, {}, timing);
        kkt.factor(timing);
    }

    Curvature curvature(int seed = 0) { return {form, blocks, iterate, kkt, seed, timing}; }

    Loose loose() const { return {.rows = values.rows, .multipliers = multipliers}; }

    std::optional<Real> negative(Curvature &curvature) const
    {
        return curvature.negative(hessian, loose());
    }

    std::optional<Real> negative()
    {
        Curvature fresh = curvature();
        return negative(fresh);
    }

    Saddle saddle() { return {curvature(), line, step, iterate, timing}; }

    Kind problem;
    Lookup lookup;
    Timing timing;
    Form form;
    Tolerances tolerances;
    std::unique_ptr<LinearSolver> solver;
    Augmented kkt;
    Blocks blocks{form};
    Boundary step;
    Violation violation{form, tolerances};
    Values values = form.values();
    Iterate iterate{form.counts(), blocks.size()};
    Iterate direction = iterate;
    Residuals residuals{form.counts(), blocks.size()};
    Reals hessian = Reals(to_size(form.hessian_pattern().entries()));
    Reals multipliers = Reals(iterate.lambda.size());
    Line line{form,
              blocks,
              violation,
              tolerances,
              {values, iterate, direction, residuals},
              {kkt, step},
              timing};
};

class SaddleTest : public testing::Test
{
  protected:
    std::unique_ptr<Env> env = biyos::test::linalg_env();
    TimingTree tree;
    Timing timing{env->stream(), tree};
};

}

TEST_F(SaddleTest, Lowest)
{
    Scene point(free_bowl, *env, timing);
    Curvature curvature = point.curvature();
    const std::optional<Real> found = point.negative(curvature);
    ASSERT_TRUE(found);
    EXPECT_GE(*found, -4.0 - kNear);
    EXPECT_LT(*found, -3.0);
    EXPECT_GT(std::abs(curvature.direction().x[2]), 0.8);
}

TEST_F(SaddleTest, Tangent)
{
    Scene point(held_bowl, *env, timing);
    Curvature curvature = point.curvature();
    const std::optional<Real> found = point.negative(curvature);
    ASSERT_TRUE(found);
    EXPECT_NEAR(*found, -1.0, 0.2);
    EXPECT_NEAR(curvature.direction().x[2], 0.0, kNear);
}

TEST_F(SaddleTest, Convex)
{
    Scene point(convex_bowl, *env, timing);
    EXPECT_FALSE(point.negative());
}

TEST_F(SaddleTest, Seeded)
{
    Scene point(free_bowl, *env, timing);
    Curvature first = point.curvature(1);
    Curvature second = point.curvature(1);
    Curvature other = point.curvature(2);
    EXPECT_EQ(point.negative(first), point.negative(second));
    EXPECT_EQ(first.direction().x, second.direction().x);
    point.negative(other);
    EXPECT_NE(first.direction().x, other.direction().x);
}

TEST_F(SaddleTest, Flat)
{
    Scene point(flat_bowl, *env, timing);
    for (int seed = 0; seed < 20; ++seed)
    {
        Curvature curvature = point.curvature(seed);
        EXPECT_FALSE(point.negative(curvature)) << seed;
    }
}

TEST_F(SaddleTest, Loose)
{
    for (Quadratic (*make)() : {capped_bowl<1>, capped_bowl<-1>})
    {
        Scene point(make, *env, timing);
        Curvature curvature = point.curvature();
        const std::optional<Real> whole = point.negative(curvature);
        point.multipliers = {1.0};
        const std::optional<Real> part = point.negative(curvature);
        point.multipliers = {3.0};
        ASSERT_TRUE(whole && part);
        const Real x = curvature.direction().x[0];
        EXPECT_NEAR(*part - *whole, 0.5 * x * x, kNear);
        EXPECT_FALSE(point.negative(curvature));
    }
}

TEST_F(SaddleTest, Inside)
{
    Scene point(walled_bowl, *env, timing);
    point.iterate.x = {1e-6};
    point.form.evaluate(point.iterate.x, point.values, timing);
    point.multipliers = {1.0};
    EXPECT_TRUE(point.negative());
}

TEST_F(SaddleTest, Undefined)
{
    Scene point(open_bowl, *env, timing);
    point.iterate.x = {1e-6};
    point.form.evaluate(point.iterate.x, point.values, timing);
    EXPECT_TRUE(point.negative());
    point.multipliers = {1.0};
    EXPECT_FALSE(point.negative());
}

TEST_F(SaddleTest, Blocks)
{
    Scene point(boxed_bowl, *env, timing);
    EXPECT_TRUE(point.negative());
    std::ranges::fill(point.iterate.w, 1.0);
    EXPECT_FALSE(point.negative());
}

TEST_F(SaddleTest, Downhill)
{
    Scene rising(tilted_bowl<1>, *env, timing);
    Scene falling(tilted_bowl<-1>, *env, timing);
    ASSERT_TRUE(rising.saddle().descent(rising.hessian, rising.loose(), kMu));
    ASSERT_TRUE(falling.saddle().descent(falling.hessian, falling.loose(), kMu));
    EXPECT_LT(rising.line.correction().x[0], 0.0);
    EXPECT_GT(falling.line.correction().x[0], 0.0);
}

TEST_F(SaddleTest, Left)
{
    Scene point(held_bowl, *env, timing);
    Saddle saddle = point.saddle();
    EXPECT_TRUE(saddle.below(0.0, 0.0));
    const std::optional<Accepted> accepted = saddle.descent(point.hessian, point.loose(), kMu);
    ASSERT_TRUE(accepted);
    const Iterate &move = point.line.correction();
    EXPECT_EQ(accepted->trials, 1);
    EXPECT_EQ(accepted->lengths.primal, 1.0);
    EXPECT_NEAR(std::abs(move.x[1]), 1.0, kClose);
    EXPECT_NEAR(move.x[2], 0.0, kNear);
    EXPECT_FALSE(saddle.below(0.0, 0.0));
    EXPECT_TRUE(saddle.below(-0.5, 0.0));
    EXPECT_FALSE(saddle.below(-0.5, 1.0));
    EXPECT_FALSE(saddle.below(-kInfinity, 0.0));
    EXPECT_TRUE(saddle.beaten(0.4));
    EXPECT_FALSE(saddle.beaten(0.6));
    saddle.clear();
    EXPECT_TRUE(saddle.below(0.0, 0.0));
}

TEST_F(SaddleTest, Slope)
{
    Scene point(tilted_bowl<1>, *env, timing);
    Saddle saddle = point.saddle();
    ASSERT_TRUE(saddle.descent(point.hessian, point.loose(), kMu));
    EXPECT_NEAR(point.line.correction().x[0], -1.0, kClose);
    EXPECT_TRUE(saddle.beaten(0.45));
    EXPECT_FALSE(saddle.beaten(0.55));
}

TEST_F(SaddleTest, Price)
{
    Scene point(bent_bowl, *env, timing);
    const std::optional<Accepted> cheap = point.saddle().descent(point.hessian, point.loose(), kMu);
    point.iterate.lambda = {100.0};
    const std::optional<Accepted> dear = point.saddle().descent(point.hessian, point.loose(), kMu);
    ASSERT_TRUE(cheap && dear);
    EXPECT_EQ(cheap->trials, 1);
    EXPECT_GT(dear->trials, 1);
}

TEST_F(SaddleTest, Charge)
{
    Scene point(bent_bowl, *env, timing);
    point.iterate.x[1] = 1e-3;
    point.form.evaluate(point.iterate.x, point.values, timing);
    measure(point.form, point.blocks, point.values, point.iterate, kMu, point.residuals, timing);
    point.iterate.lambda = {100.0};
    const Real theta = point.line.current(kMu).theta;
    const Real dear = 100.0 * point.tolerances.allowance(0.0, {});
    Saddle saddle = point.saddle();
    EXPECT_EQ(saddle.charge(theta + 1.0), 0.0);
    ASSERT_TRUE(saddle.descent(point.hessian, point.loose(), kMu));
    EXPECT_GT(theta, 0.0);
    EXPECT_EQ(saddle.charge(0.0), 0.0);
    EXPECT_EQ(saddle.charge(theta), 0.0);
    EXPECT_NEAR(saddle.charge(theta + 1.0), dear, kNear);
    saddle.clear();
    EXPECT_EQ(saddle.charge(1.0), 0.0);
}

TEST_F(SaddleTest, Credit)
{
    Scene point(circle, *env, timing, 1e-8);
    point.hessian = {-2.0};
    point.iterate.lambda = {1.0};
    EXPECT_FALSE(point.saddle().descent(point.hessian, point.loose(), kMu));
}

TEST_F(SaddleTest, Short)
{
    Scene point(boxed_bowl, *env, timing);
    EXPECT_TRUE(point.saddle().descent(point.hessian, point.loose(), kMu));
    point.hessian = {-1e6};
    EXPECT_FALSE(point.saddle().descent(point.hessian, point.loose(), kMu));
}

TEST_F(SaddleTest, Both)
{
    Scene point(boxed_bowl, *env, timing);
    EXPECT_FALSE(point.saddle().descent(point.hessian, point.loose(), 10.0));
    point.iterate.x = {0.5};
    point.form.evaluate(point.iterate.x, point.values, timing);
    EXPECT_FALSE(point.saddle().descent(point.hessian, point.loose(), 10.0));
}

TEST_F(SaddleTest, Stays)
{
    Scene point(convex_bowl, *env, timing);
    Saddle saddle = point.saddle();
    EXPECT_FALSE(saddle.descent(point.hessian, point.loose(), kMu));
    EXPECT_TRUE(saddle.below(0.0, 0.0));
}
