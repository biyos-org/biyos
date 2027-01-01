#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "pair.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <memory>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Blocks;
using biyos::ipm::Form;
using biyos::test::Bound;
using biyos::test::Pair;
using biyos::test::Quadratic;
using biyos::test::Row;

using Reals = std::vector<Real>;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

Quadratic boxed(Real lower, Real upper)
{
    const std::vector<Bound> variables{{.lower = lower, .upper = upper}};
    return {{.linear = {0.0}, .quadratic = {}}, variables, {}};
}

Quadratic capped()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0}};
    const std::vector<Row> rows{{.function = {.linear = {1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 1.0}}};
    return {{.linear = {0.0}, .quadratic = {}}, variables, rows};
}

class BlocksTest : public testing::Test
{
  protected:
    Form built(Quadratic &problem) { return Form::build(problem, Lookup(options), timing); }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
};

}

TEST_F(BlocksTest, Orthant)
{
    Quadratic problem = boxed(0.0, 1.0);
    const Form form = built(problem);
    const Blocks blocks(form);
    const Reals u{0.5, 2.0};
    const Reals w{2.0, 0.25};
    EXPECT_EQ(blocks.degree(), 2);
    EXPECT_EQ(blocks.complementarity(u, w), 1.5);
    EXPECT_EQ(blocks.average(u, w), 0.75);
}

TEST_F(BlocksTest, Transposed)
{
    Quadratic problem = capped();
    const Form form = built(problem);
    const Blocks blocks(form);
    Reals x{9.0};
    Reals s{9.0};
    blocks.multiply_transposed(Reals{2.0, 0.25, 0.5}, x, s);
    EXPECT_EQ(x, Reals{1.75});
    EXPECT_EQ(s, Reals{-0.5});
}

TEST_F(BlocksTest, Sums)
{
    Quadratic problem = boxed(0.0, 1.0);
    const Form form = built(problem);
    Blocks blocks(form);
    blocks.add(std::make_unique<Pair>(std::vector<Index>{0, 0}, Reals{1.0, 1.0}));
    const Reals u{0.5, 2.0, 3.0, 1.0};
    const Reals w{2.0, 0.25, 1.0, 2.0};
    EXPECT_EQ(blocks.degree(), 4);
    EXPECT_EQ(blocks.complementarity(u, w), 6.5);
    EXPECT_EQ(blocks.average(u, w), 1.625);
}

TEST_F(BlocksTest, Magnitude)
{
    Quadratic problem = boxed(0.0, 1.0);
    const Form form = built(problem);
    Blocks blocks(form);
    blocks.add(std::make_unique<Pair>(std::vector<Index>{0, 0}, Reals{1.0, 1.0}));
    const Reals u{0.5, 2.0, 3.0, 1.0};
    EXPECT_DOUBLE_EQ(blocks.barrier(u), -std::log(8.0));
    const Real sides = Blocks(form).magnitude(Reals{0.5, 2.0});
    EXPECT_DOUBLE_EQ(blocks.magnitude(u), sides + std::log(8.0));
}

TEST_F(BlocksTest, Empty)
{
    Quadratic problem = boxed(-kInfinity, kInfinity);
    const Form form = built(problem);
    const Blocks blocks(form);
    EXPECT_EQ(blocks.degree(), 0);
    EXPECT_EQ(blocks.complementarity(Reals{}, Reals{}), 0.0);
    EXPECT_EQ(blocks.average(Reals{}, Reals{}), 0.0);
    EXPECT_EQ(blocks.centrality(Reals{}, Reals{}, 1.0), kInfinity);
}

TEST_F(BlocksTest, Centrality)
{
    Quadratic problem = boxed(0.0, 1.0);
    const Form form = built(problem);
    Blocks blocks(form);
    blocks.add(std::make_unique<Pair>(std::vector<Index>{0, 0}, Reals{1.0, 1.0}));
    const Reals u{0.5, 2.0, 3.0, 1.0};
    const Reals w{2.0, 0.25, 1.0, 2.0};
    EXPECT_EQ(blocks.centrality(u, w, 0.5), 1.0);
    const Reals tight{2.0, 0.25, 0.1, 0.1};
    EXPECT_EQ(blocks.centrality(u, tight, 0.5), 0.4);
    const Reals first{kNan, 0.25, 1.0, 2.0};
    EXPECT_TRUE(std::isnan(blocks.centrality(u, first, 0.5)));
    const Reals last{2.0, 0.25, kNan, 2.0};
    EXPECT_TRUE(std::isnan(blocks.centrality(u, last, 0.5)));
}
