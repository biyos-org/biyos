#include "linalg/scale/none.hpp"
#include "linalg/scale/ruiz.hpp"
#include "linalg/scale/scale.hpp"

#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "held.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"
#include "scalings.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>
#include <ranges>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Option;
using biyos::Real;
using biyos::TimingTree;
using biyos::to_size;
using biyos::linalg::column_largest;
using biyos::linalg::largest_scaled;
using biyos::linalg::Matrix;
using biyos::linalg::Pattern;
using biyos::linalg::Ruiz;
using biyos::linalg::Scale;
using biyos::linalg::Scaling;
using biyos::linalg::Unscaled;
using biyos::test::assemble;
using biyos::test::brick_name;
using biyos::test::chain;
using biyos::test::Contract;
using biyos::test::held;
using biyos::test::linalg_env;
using biyos::test::normal;
using biyos::test::refusal;
using biyos::test::registered;
using biyos::test::same;
using biyos::test::scaled;
using biyos::test::selected;
using biyos::test::small;
using biyos::test::System;
using biyos::test::unbalanced;

std::string refused(std::vector<Real> values)
{
    Unscaled unscaled;
    return refusal([&] { scaled(unscaled, small().pattern(), values); });
}

std::vector<Matrix> matrices()
{
    std::vector<Matrix> made{small(), chain(), assemble(0, {})};
    for (const System &system : unbalanced())
    {
        made.push_back(system.matrix);
    }
    return made;
}

class ScalingTest : public Contract<Scaling, linalg_env>
{
};

}

TEST(ScaleTest, Unscaled)
{
    Unscaled unscaled;
    const Scale scale = scaled(unscaled, small());
    EXPECT_TRUE(same(scale.d, std::vector<Real>{1.0, 1.0, 1.0}));
    EXPECT_EQ(scale.partners, (std::vector<Index>{-1, -1, -1}));
    EXPECT_EQ(scale.rank, -1);
    EXPECT_FALSE(unscaled.capabilities().matching);
    EXPECT_FALSE(unscaled.capabilities().rank);
}

TEST(ScaleTest, Empty)
{
    Unscaled unscaled;
    const Scale scale = scaled(unscaled, Pattern(0, {0}, {}), {});
    EXPECT_TRUE(scale.d.empty());
    EXPECT_TRUE(scale.partners.empty());
}

TEST(ScaleTest, ValueCount)
{
    EXPECT_EQ(refused({1.0, 2.0, 3.0}), "invalid argument: values: 3 for 4 entries");
    EXPECT_EQ(refused({1.0, 2.0, 3.0, 4.0, 5.0}), "invalid argument: values: 5 for 4 entries");
}

TEST(ScaleTest, NotFinite)
{
    const Real infinity = std::numeric_limits<Real>::infinity();
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_EQ(refused({1.0, infinity, 3.0, 4.0}), "invalid argument: value 1: is not finite");
    EXPECT_EQ(refused({1.0, 2.0, 3.0, -infinity}), "invalid argument: value 3: is not finite");
    EXPECT_EQ(refused({nan, 2.0, 3.0, 4.0}), "invalid argument: value 0: is not finite");
}

TEST(ScaleTest, Largest)
{
    const Matrix matrix = small();
    EXPECT_EQ(largest_scaled(matrix.pattern(), matrix.values(), std::vector<Real>{1, 1, 1}), 16.0);
    EXPECT_EQ(largest_scaled(matrix.pattern(), matrix.values(), std::vector<Real>{1, 0.5, 16}),
              64.0);
    const std::vector<Real> negative{4.0, -32.0, 16.0, 0.25};
    EXPECT_EQ(largest_scaled(matrix.pattern(), negative, std::vector<Real>{1, 1, 1}), 32.0);
    EXPECT_EQ(largest_scaled(Pattern(0, {0}, {}), {}, {}), 0.0);
}

std::vector<Real> columns_of(std::span<const Real> values, std::vector<Real> scale)
{
    const Matrix matrix = small();
    std::vector<Real> largest(3, 1e300);
    column_largest(matrix.pattern(), values, scale, largest);
    return largest;
}

TEST(ScaleTest, ColumnLargest)
{
    const Matrix matrix = small();
    EXPECT_EQ(columns_of(matrix.values(), {1, 1, 1}), (std::vector<Real>{4, 16, 0.25}));
    EXPECT_EQ(columns_of(matrix.values(), {1, 0.5, 16}), (std::vector<Real>{4, 4, 64}));
    const std::vector<Real> negative{4.0, -32.0, 16.0, 0.25};
    EXPECT_EQ(columns_of(negative, {1, 1, 1}), (std::vector<Real>{32, 32, 0.25}));
    const std::vector<Real> zero{0.0, 0.0, 0.0, 0.0};
    EXPECT_EQ(columns_of(zero, {1, 1, 1}), (std::vector<Real>{0, 0, 0}));
}

TEST(ScaleTest, Timed)
{
    Env env;
    TimingTree tree;
    Unscaled unscaled;
    const Matrix matrix = small();
    unscaled.prepare(3, 4);
    Scale scale;
    unscaled.scale(matrix.pattern(), matrix.values(), scale, {env.stream(), tree});
    const auto named = [](const TimingTree::Node &node) { return node.name == "scale"; };
    EXPECT_EQ(std::ranges::count_if(tree.nodes(), named), 1);
}

TEST_P(ScalingTest, Contract)
{
    const auto brick = made();
    for (const Matrix &matrix : matrices())
    {
        const Scale scale = scaled(*brick, matrix);
        EXPECT_EQ(scale.d.size(), to_size(matrix.pattern().size()));
        EXPECT_TRUE(std::ranges::all_of(scale.d, normal));
        EXPECT_EQ(scale.partners, std::vector<Index>(scale.d.size(), -1));
        EXPECT_EQ(scale.rank, -1);
    }
}

TEST_P(ScalingTest, Repeats)
{
    const auto brick = made();
    const auto other = made();
    for (const Matrix &matrix : matrices())
    {
        const Scale first = scaled(*brick, matrix);
        EXPECT_TRUE(same(scaled(*brick, matrix).d, first.d));
        EXPECT_TRUE(same(scaled(*other, matrix).d, first.d));
    }
}

TEST_P(ScalingTest, Reused)
{
    const auto brick = made();
    const auto other = made();
    Scale scale{.d = {3.0}, .partners = {0}, .rank = 1};
    for (const Matrix &matrix : matrices())
    {
        scaled(*brick, matrix, scale);
        EXPECT_TRUE(same(scale.d, scaled(*other, matrix).d));
        EXPECT_EQ(scale.partners, std::vector<Index>(scale.d.size(), -1));
        EXPECT_EQ(scale.rank, -1);
    }
}

TEST_P(ScalingTest, Refuses)
{
    const auto brick = made();
    const auto counted = [&] { scaled(*brick, small().pattern(), {}); };
    EXPECT_EQ(refusal(counted), "invalid argument: values: 0 for 4 entries");
}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         ScalingTest,
                         testing::ValuesIn(registered<Scaling, linalg_env>()),
                         brick_name);

TEST(ScaleTest, Listed)
{
    EXPECT_EQ((registered<Scaling, linalg_env>()), (std::vector<std::string>{"none", "ruiz"}));
}

TEST(ScaleTest, Owned)
{
    const auto env = linalg_env();
    const std::vector<Option> ruiz{Option::ScaleRuizSweeps, Option::ScaleRuizTol};
    EXPECT_EQ(held(env->registry().options<Scaling>("ruiz")), ruiz);
    EXPECT_TRUE(env->registry().options<Scaling>("none").empty());
}

TEST(ScaleTest, Selected)
{
    const auto env = linalg_env();
    EXPECT_NE(dynamic_cast<Ruiz *>(selected(*env).get()), nullptr);
}

TEST(ScaleTest, SelectedNone)
{
    const auto env = linalg_env();
    env->options().set_string(Option::LinalgScale, "none");
    EXPECT_NE(dynamic_cast<Unscaled *>(selected(*env).get()), nullptr);
}
