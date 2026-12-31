#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/augmented.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/kkt/normal.hpp"
#include "ipm/newton/leeway.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/vector/norm.hpp"
#include "logged.hpp"
#include "problems.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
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
using biyos::ipm::Accuracy;
using biyos::ipm::Augmented;
using biyos::ipm::Blocks;
using biyos::ipm::Delta;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Kkt;
using biyos::ipm::Leeway;
using biyos::ipm::Normal;
using biyos::ipm::Residuals;
using biyos::ipm::Values;
using biyos::linalg::infinity_norm;
using biyos::linalg::LinearSolver;
using biyos::linalg::Refinement;
using biyos::linalg::Refining;
using biyos::test::inconsistent;
using biyos::test::linalg_env;
using biyos::test::Logged;
using biyos::test::Quadratic;
using biyos::test::registered;
using biyos::test::skewed;
using biyos::test::weak;

using Reals = std::vector<Real>;
using Names = std::tuple<std::string, std::string>;

constexpr Real kMu = 0.1;
constexpr Real kTarget = 1e-10;
constexpr Real kStart = 0.5;
constexpr Delta kShift{.w = 1e-4, .c = 1e-9};
constexpr Refining::Settings kSettings{.target = kTarget, .ratio = 0.5, .cap = 10};

std::string names_of(const testing::TestParamInfo<Names> &info)
{
    return std::get<0>(info.param) + "_" + std::get<1>(info.param);
}

struct Scene
{
    Scene(Quadratic &problem, const Lookup &lookup, Timing timing)
        : form(Form::build(problem, lookup, timing))
    {
        iterate.x.assign(iterate.x.size(), kStart);
        form.evaluate(iterate.x, values, timing);
        form.hessian(iterate.x, 1.0, Reals(iterate.lambda.size()), hessian, timing);
        measure(form, blocks, values, iterate, kMu, residuals, timing);
    }

    Form form;
    Blocks blocks{form};
    Values values = form.values();
    Reals hessian = Reals(to_size(form.hessian_pattern().entries()));
    Iterate iterate{form.counts(), blocks.size()};
    Residuals residuals{form.counts(), blocks.size()};
};

struct System
{
    Refinement solve(const Scene &scene)
    {
        return kkt->solve(scene.residuals, kMu, direction, timing).refinement.value();
    }

    Refinement refine(const Scene &scene)
    {
        return kkt->refine(scene.residuals, kMu, direction, timing).refinement.value();
    }

    void factor(const Scene &scene, Delta delta, Delta kept)
    {
        ASSERT_TRUE(kkt->assemble(scene.iterate, scene.values, scene.hessian, delta, kept, timing));
        kkt->factor(timing);
    }

    std::unique_ptr<Logged::Log> log;
    std::unique_ptr<LinearSolver> solver;
    std::unique_ptr<Kkt> kkt;
    Iterate direction;
    Timing timing;
};

class RowTest : public testing::TestWithParam<Names>
{
  protected:
    std::unique_ptr<Kkt> brick(Logged::Log &log)
    {
        std::unique_ptr<Refining> refining =
            std::make_unique<Logged>(env->registry().make<Refining>("classic", lookup), log);
        const Tolerances tolerances(lookup);
        if (std::get<0>(GetParam()) == "normal")
        {
            return std::make_unique<Normal>(std::move(refining),
                                            kSettings,
                                            tolerances,
                                            std::nullopt);
        }
        return std::make_unique<Augmented>(std::move(refining), kSettings, tolerances);
    }

    System system(const Scene &scene, bool refusing = false)
    {
        System made{
            .log = std::make_unique<Logged::Log>(Logged::Log{.refusing = refusing}),
            .solver = env->registry().make<LinearSolver>(std::get<1>(GetParam()), lookup),
            .kkt = {},
            .direction = Iterate(scene.form.counts(), scene.blocks.size()),
            .timing = timing,
        };
        made.kkt = brick(*made.log);
        made.kkt->prepare(scene.form, scene.blocks, *made.solver, timing);
        return made;
    }

    int targets() const { return std::get<0>(GetParam()) == "normal" ? 2 : 1; }

    std::unique_ptr<Env> env = linalg_env();
    Lookup lookup{env->options()};
    TimingTree tree;
    Timing timing{env->stream(), tree};
};

void expect_rows(const Scene &scene, const Iterate &direction)
{
    const biyos::linalg::Columns &jacobian = scene.form.jacobian_pattern();
    const Reals &primal = scene.residuals.primal;
    const Real share = Leeway::kShare * infinity_norm(primal);
    Reals products(primal.size());
    multiply(jacobian, scene.values.jacobian, direction.x, products);
    for (std::size_t i = 0; i < products.size(); ++i)
    {
        EXPECT_NEAR(products[i], -primal[i], share) << "row " << i;
    }
}

void expect_same(const Iterate &expected, const Iterate &actual)
{
    EXPECT_EQ(actual.x, expected.x);
    EXPECT_EQ(actual.s, expected.s);
    EXPECT_EQ(actual.lambda, expected.lambda);
    EXPECT_EQ(actual.w, expected.w);
}

}

TEST_P(RowTest, Weak)
{
    Quadratic model = weak();
    const Scene scene(model, lookup, timing);
    System settled = system(scene);
    settled.factor(scene, kShift, {});
    EXPECT_NE(settled.solve(scene).outcome, Refinement::Outcome::Refused);
    EXPECT_EQ(settled.log->settles, 1);
    expect_rows(scene, settled.direction);
    EXPECT_NEAR(settled.direction.x[1], 1.0, Leeway::kShare);
    settled.refine(scene);
    EXPECT_EQ(settled.log->settles, 2);
    expect_rows(scene, settled.direction);
}

TEST_P(RowTest, Skewed)
{
    Quadratic model = skewed();
    const Scene scene(model, lookup, timing);
    System settled = system(scene);
    settled.factor(scene, kShift, {});
    EXPECT_NE(settled.solve(scene).outcome, Refinement::Outcome::Refused);
    EXPECT_EQ(settled.log->settles, 1);
    expect_rows(scene, settled.direction);
    EXPECT_LT(std::abs(settled.direction.x[1]), 100.0);
}

TEST_P(RowTest, Refused)
{
    Quadratic model = inconsistent();
    const Scene scene(model, lookup, timing);
    for (const Delta kept : {Delta{}, kShift})
    {
        SCOPED_TRACE(kept.c);
        System settled = system(scene);
        System shifted = system(scene, true);
        settled.factor(scene, kShift, kept);
        shifted.factor(scene, kShift, kept);
        settled.solve(scene);
        shifted.solve(scene);
        EXPECT_GT(std::abs(settled.direction.lambda[0]), 1.0);
        expect_same(shifted.direction, settled.direction);
        settled.refine(scene);
        shifted.refine(scene);
        expect_same(shifted.direction, settled.direction);
        settled.solve(scene);
        shifted.solve(scene);
        expect_same(shifted.direction, settled.direction);
        EXPECT_EQ(settled.log->settles, targets());
        settled.factor(scene, kShift, kept);
        settled.solve(scene);
        EXPECT_EQ(settled.log->settles, 2 * targets());
        expect_same(shifted.direction, settled.direction);
    }
}

TEST_P(RowTest, Corrected)
{
    Quadratic model = inconsistent();
    const Scene scene(model, lookup, timing);
    System settled = system(scene);
    System shifted = system(scene, true);
    settled.factor(scene, kShift, kShift);
    shifted.factor(scene, kShift, kShift);
    settled.direction.x.assign(settled.direction.x.size(), kStart);
    shifted.direction = settled.direction;
    settled.refine(scene);
    shifted.refine(scene);
    EXPECT_EQ(settled.log->settles, targets());
    expect_same(shifted.direction, settled.direction);
}

TEST_P(RowTest, Unshifted)
{
    Quadratic model = weak();
    const Scene scene(model, lookup, timing);
    System settled = system(scene);
    settled.factor(scene, {.w = kShift.w, .c = 0.0}, {});
    settled.solve(scene);
    settled.refine(scene);
    EXPECT_EQ(settled.log->settles, 0);
}

TEST_P(RowTest, Accuracy)
{
    Quadratic model = inconsistent();
    const Scene scene(model, lookup, timing);
    System settled = system(scene);
    settled.factor(scene, kShift, kShift);
    const Refinement refinement = settled.solve(scene);
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Converged);
    const Accuracy accuracy = settled.kkt->take_accuracy();
    EXPECT_EQ(accuracy.backward, refinement.backward.worst());
    EXPECT_FALSE(accuracy.inexact);
}

TEST_P(RowTest, Overflow)
{
    Quadratic model = weak();
    const Scene scene(model, lookup, timing);
    System settled = system(scene);
    settled.factor(scene, kShift, {});
    Residuals overflowed = scene.residuals;
    overflowed.primal[0] = kInfinity;
    Iterate &direction = settled.direction;
    EXPECT_FALSE(settled.kkt->solve(overflowed, kMu, direction, timing).refinement.has_value());
    settled.solve(scene);
    EXPECT_EQ(settled.log->settles, 1);
    expect_rows(scene, settled.direction);
}

INSTANTIATE_TEST_SUITE_P(
    Bricks,
    RowTest,
    testing::Combine(testing::Values("augmented", "normal"),
                     testing::ValuesIn(registered<LinearSolver, linalg_env>())),
    names_of);
