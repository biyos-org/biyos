#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/step/boundary.hpp"
#include "ipm/step/step.hpp"
#include "pair.hpp"
#include "quadratic.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::ipm::advance;
using biyos::ipm::Blocks;
using biyos::ipm::Boundary;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::row_length;
using biyos::ipm::Stride;
using biyos::ipm::stride_of;
using biyos::test::Bound;
using biyos::test::failure;
using biyos::test::Pair;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Spans;
using biyos::test::spans;
using biyos::test::top;

using Reals = std::vector<Real>;

constexpr Real kMu = 0.1;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kSlack = 4.0;

Quadratic bounded()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 4.0},
                                       {.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -1.0, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 0.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 0.0, .upper = 3.0}}};
    return {{.linear = {0.0, 0.0, 0.0}, .quadratic = {}}, variables, rows};
}

class StepTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        iterate.x = {1.0, 5.0, 0.0};
        iterate.s = {1.0};
        iterate.w.assign(iterate.w.size(), 1.0);
        direction.x = {-2.0, -100.0, -4.0};
        direction.s = {1.0};
        direction.w = {-0.5, 1.0, -2.0, 0.5, 1.0};
        step.prepare(blocks);
    }

    void add_pair()
    {
        blocks.add(std::make_unique<Pair>(std::vector<Index>{1, 3}, Reals{1.0, 1.0}));
        iterate.w.resize(to_size(blocks.size()), 1.0);
        iterate.w[5] = 2.0;
        direction.w.resize(iterate.w.size(), 0.0);
        step.prepare(blocks);
    }

    Reals gaps(const Iterate &point) const
    {
        Reals u(to_size(blocks.size()));
        blocks.select(point.x, point.s, u);
        return u;
    }

    Iterate moved(Real alpha) const
    {
        Iterate point = iterate;
        for (std::size_t j = 0; j < point.x.size(); ++j)
        {
            point.x[j] += alpha * direction.x[j];
        }
        for (std::size_t k = 0; k < point.s.size(); ++k)
        {
            point.s[k] += alpha * direction.s[k];
        }
        for (std::size_t k = 0; k < point.w.size(); ++k)
        {
            point.w[k] += alpha * direction.w[k];
        }
        return point;
    }

    void expect_kept(const Reals &before, const Reals &after, Real fraction) const
    {
        for (std::size_t k = 0; k < before.size(); ++k)
        {
            EXPECT_GE(after[k], (1.0 - fraction) * before[k] - kSlack * kEpsilon * before[k])
                << "entry " << k;
        }
    }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Quadratic problem = bounded();
    Form form = Form::build(problem, Lookup(options), timing);
    Blocks blocks{form};
    Iterate iterate{form.counts(), blocks.size()};
    Iterate direction{form.counts(), blocks.size()};
    Boundary step;
};

}

TEST_F(StepTest, Lengths)
{
    ASSERT_EQ(blocks.size(), 5);
    const Reals u = gaps(iterate);
    const Lengths lengths = step.lengths(iterate, direction, kMu, timing);
    EXPECT_EQ(lengths.primal, Boundary::kFraction * u[1] / 4.0);
    EXPECT_EQ(lengths.dual, Boundary::kFraction * 0.5);
    add_pair();
    direction.w = {-0.5, 1.0, -2.0, 0.5, 1.0, -4.0, 0.0};
    const Lengths paired = step.lengths(iterate, direction, kMu, timing);
    EXPECT_DOUBLE_EQ(paired.primal, Boundary::kFraction * 4.0 / 101.0);
    EXPECT_DOUBLE_EQ(paired.dual, Boundary::kFraction * 0.25);
}

TEST_F(StepTest, Kept)
{
    const Lengths lengths = step.lengths(iterate, direction, kMu, timing);
    expect_kept(gaps(iterate), gaps(moved(lengths.primal)), Boundary::kFraction);
    expect_kept(iterate.w, moved(lengths.dual).w, Boundary::kFraction);
}

TEST_F(StepTest, Fraction)
{
    const Real mu = 1e-3;
    const Reals u = gaps(iterate);
    const Lengths lengths = step.lengths(iterate, direction, mu, timing);
    EXPECT_EQ(lengths.primal, (1.0 - mu) * u[1] / 4.0);
    EXPECT_EQ(lengths.dual, (1.0 - mu) * 0.5);
    expect_kept(u, gaps(moved(lengths.primal)), 1.0 - mu);
}

TEST_F(StepTest, Free)
{
    direction.x = {0.0, -1e300, 0.0};
    direction.s = {0.0};
    direction.w.assign(direction.w.size(), 0.0);
    const Lengths lengths = step.lengths(iterate, direction, kMu, timing);
    EXPECT_EQ(lengths.primal, 1.0);
    EXPECT_EQ(lengths.dual, 1.0);
}

TEST_F(StepTest, Full)
{
    direction.x = {0.5, -3.0, 2.0};
    direction.s = {-0.5};
    direction.w = {0.0, 1.0, -0.5, 2.0, -0.25};
    const Lengths lengths = step.lengths(iterate, direction, kMu, timing);
    EXPECT_EQ(lengths.primal, 1.0);
    EXPECT_EQ(lengths.dual, 1.0);
}

TEST_F(StepTest, Reset)
{
    iterate.x = {0.5, 0.0, 1.0};
    iterate.s = {2.5};
    iterate.w = {1e12, 1e-15, 1.0, 3e9, 1e-12};
    const Reals u = gaps(iterate);
    step.reset(iterate, kMu, timing);
    const Real deviation = Boundary::kDeviation;
    EXPECT_EQ(iterate.w,
              (Reals{deviation * kMu / u[0],
                     kMu / (deviation * u[1]),
                     1.0,
                     deviation * kMu / u[3],
                     kMu / (deviation * u[4])}));
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        EXPECT_LE(iterate.w[k], deviation * kMu / u[k]) << "entry " << k;
        EXPECT_GE(iterate.w[k], kMu / (deviation * u[k])) << "entry " << k;
    }
    add_pair();
    iterate.w[5] = 0.5;
    iterate.w[6] = -1.0;
    step.reset(iterate, kMu, timing);
    EXPECT_EQ(iterate.w[5], 1.0 + kMu / deviation);
    EXPECT_EQ(iterate.w[6], -1.0);
}

TEST_F(StepTest, Constants)
{
    EXPECT_EQ(Boundary::kFraction, 0.99);
    EXPECT_EQ(Boundary::kDeviation, 1e10);
}

TEST_F(StepTest, Binding)
{
    add_pair();
    direction.x = {-2.0, 0.0, -4.0};
    direction.w = {-0.5, 1.0, -2.0, 0.5, 1.0, -1.0, 0.5};
    const Lengths lengths = step.lengths(iterate, direction, kMu, timing);
    EXPECT_EQ(lengths.primal, Boundary::kFraction * gaps(iterate)[1] / 4.0);
    EXPECT_EQ(lengths.dual, Boundary::kFraction * 0.5);
}

TEST_F(StepTest, Nan)
{
    add_pair();
    direction.x[0] = kNan;
    const Lengths primal = step.lengths(iterate, direction, kMu, timing);
    EXPECT_TRUE(std::isnan(primal.primal));
    EXPECT_FALSE(std::isnan(primal.dual));
    direction.x[0] = -2.0;
    direction.w[0] = kNan;
    const Lengths dual = step.lengths(iterate, direction, kMu, timing);
    EXPECT_FALSE(std::isnan(dual.primal));
    EXPECT_TRUE(std::isnan(dual.dual));
}

TEST_F(StepTest, Timing)
{
    add_pair();
    TimingTree timings;
    const Timing timed{env.stream(), timings};
    for (int k = 0; k < 2; ++k)
    {
        step.lengths(iterate, direction, kMu, timed);
    }
    step.reset(iterate, kMu, timed);
    EXPECT_EQ(spans(timings, TimingTree::kNone), (Spans{{"step", 2}, {"reset", 1}}));
    EXPECT_TRUE(spans(timings, top(timings, "step")).empty());
    EXPECT_TRUE(spans(timings, top(timings, "reset")).empty());
}

TEST_F(StepTest, Unprepared)
{
    Boundary fresh;
    EXPECT_EQ(failure([&] { fresh.lengths(iterate, direction, kMu, timing); }),
              "internal error: step: lengths before prepare");
    EXPECT_EQ(failure([&] { fresh.reset(iterate, kMu, timing); }),
              "internal error: step: reset before prepare");
}

TEST(AdvanceTest, Point)
{
    const Reals from{1.0, 2.0};
    const Reals direction{-2.0, 4.0};
    Reals to(2);
    advance(from, direction, 0.25, to);
    EXPECT_EQ(to, (Reals{0.5, 3.0}));
    advance(from, direction, 0.0, to);
    EXPECT_EQ(to, from);
}

TEST(StrideTest, Rows)
{
    const Lengths lengths{.primal = 0.5, .dual = 0.25};
    const Stride linear = stride_of(lengths, row_length(true));
    EXPECT_EQ(linear.primal, lengths.primal);
    EXPECT_EQ(linear.rows, lengths.dual);
    EXPECT_EQ(linear.bounds, lengths.dual);
    const Stride curved = stride_of(lengths, row_length(false));
    EXPECT_EQ(curved.primal, lengths.primal);
    EXPECT_EQ(curved.rows, lengths.primal);
    EXPECT_EQ(curved.bounds, lengths.dual);
}
