#include "linalg/scale/none.hpp"
#include "linalg/scale/scale.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"
#include "scalings.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>
#include <ranges>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Real;
using biyos::TimingTree;
using biyos::linalg::Matrix;
using biyos::linalg::Pattern;
using biyos::linalg::Scale;
using biyos::linalg::Unscaled;
using biyos::test::refusal;
using biyos::test::same;
using biyos::test::scaled;
using biyos::test::small;

std::string refused(std::vector<Real> values)
{
    Unscaled unscaled;
    return refusal([&] { scaled(unscaled, small().pattern(), values); });
}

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

TEST(ScaleTest, Timed)
{
    Env env;
    TimingTree tree;
    Unscaled unscaled;
    const Matrix matrix = small();
    unscaled.prepare(3, 4);
    unscaled.scale(matrix.pattern(), matrix.values(), {env.stream(), tree});
    const auto named = [](const TimingTree::Node &node) { return node.name == "scale"; };
    EXPECT_EQ(std::ranges::count_if(tree.nodes(), named), 1);
}
