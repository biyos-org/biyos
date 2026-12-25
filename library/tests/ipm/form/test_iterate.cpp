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
#include "ipm/kkt/augmented.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/step/boundary.hpp"
#include "ipm/step/step.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Augmented;
using biyos::ipm::Blocks;
using biyos::ipm::Boundary;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::measure;
using biyos::ipm::Residuals;
using biyos::ipm::row_length;
using biyos::ipm::stride_of;
using biyos::ipm::Values;
using biyos::linalg::LinearSolver;
using biyos::linalg::Refining;
using biyos::test::Bound;
using biyos::test::Quadratic;
using biyos::test::Row;
using Reals = std::vector<Real>;

constexpr Real kMu = 0.1;

Quadratic linear()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity},
                                       {.lower = 0.0, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 2.0}, .quadratic = {}},
                                 .bound = {.lower = 2.5, .upper = 2.5}},
                                {.function = {.linear = {1.0, -1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 1.0}}};
    return Quadratic({.linear = {1.0, 3.0}, .quadratic = {}}, variables, rows);
}

}

TEST(IterateTest, Sizes)
{
    const Iterate iterate({.variables = 2, .rows = 3, .slacks = 1}, 4);
    EXPECT_EQ(iterate.x.size(), 2U);
    EXPECT_EQ(iterate.s.size(), 1U);
    EXPECT_EQ(iterate.lambda.size(), 3U);
    EXPECT_EQ(iterate.w.size(), 4U);
}

TEST(IterateTest, Move)
{
    Iterate iterate({.variables = 2, .rows = 1, .slacks = 1}, 2);
    iterate.x = {1.0, 2.0};
    iterate.s = {3.0};
    iterate.lambda = {-1.0};
    iterate.w = {4.0, 5.0};
    Iterate direction = iterate;
    direction.x = {2.0, -4.0};
    direction.s = {8.0};
    direction.lambda = {4.0};
    direction.w = {-8.0, 16.0};
    move(iterate, direction, {.primal = 0.5, .rows = 0.125, .bounds = 0.25});
    EXPECT_EQ(iterate.x, (Reals{2.0, 0.0}));
    EXPECT_EQ(iterate.s, (Reals{7.0}));
    EXPECT_EQ(iterate.lambda, (Reals{-0.5}));
    EXPECT_EQ(iterate.w, (Reals{2.0, 9.0}));
}

class MoveTest : public testing::Test
{
  protected:
    MoveTest()
    {
        iterate.x = {1.0, 2.0};
        iterate.s = {0.5};
        iterate.w.assign(iterate.w.size(), 1.0);
        step.prepare(blocks);
        kkt.prepare(form, blocks, *solver, timing);
    }

    Residuals measured()
    {
        Residuals residuals{form.counts(), blocks.size()};
        form.evaluate(iterate.x, values, timing);
        measure(form, blocks, values, iterate, kMu, residuals, timing);
        return residuals;
    }

    void expect_scaled(std::span<const Real> after, std::span<const Real> before, Real scale)
    {
        ASSERT_EQ(after.size(), before.size());
        for (std::size_t i = 0; i < after.size(); ++i)
        {
            EXPECT_TRUE(tolerances.approx_equal(after[i], scale * before[i]))
                << i << ": " << after[i] << " against " << scale * before[i];
        }
    }

    std::unique_ptr<Env> env = biyos::test::linalg_env();
    Options options{*env};
    Lookup lookup{options};
    Tolerances tolerances{lookup};
    TimingTree tree;
    Timing timing{env->stream(), tree};
    Quadratic problem = linear();
    Form form = Form::build(problem, lookup, timing);
    Blocks blocks{form};
    Values values = form.values();
    Iterate iterate{form.counts(), blocks.size()};
    Reals hessian = Reals(to_size(form.hessian_pattern().entries()));
    std::unique_ptr<LinearSolver> solver = env->registry().select<LinearSolver>(lookup);
    Augmented kkt{env->registry().make<Refining>("classic", lookup),
                  biyos::linalg::settings_of(lookup),
                  Tolerances(lookup)};
    Boundary step;
};

TEST_F(MoveTest, Dual)
{
    const Residuals before = measured();
    ASSERT_TRUE(kkt.assemble(iterate, values, hessian, {}, {}, timing));
    kkt.factor(timing);
    Iterate direction(form.counts(), blocks.size());
    kkt.solve(before, kMu, direction, timing);
    const Lengths lengths = step.lengths(iterate, direction, kMu, timing);
    ASSERT_FALSE(tolerances.approx_equal(lengths.primal, lengths.dual));
    move(iterate, direction, stride_of(lengths, row_length(form.linear())));
    const Residuals after = measured();
    expect_scaled(after.dual.x, before.dual.x, 1.0 - lengths.dual);
    expect_scaled(after.dual.s, before.dual.s, 1.0 - lengths.dual);
}
