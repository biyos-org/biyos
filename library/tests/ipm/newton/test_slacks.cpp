#include "ipm/newton/slacks.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "ipm/form/form.hpp"
#include "linalg/sparse/matrix.hpp"
#include "problems.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace
{

using biyos::Env;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Form;
using biyos::ipm::newton::Slacks;
using biyos::linalg::Matrix;
using biyos::test::assemble;
using biyos::test::Bound;
using biyos::test::Entry;
using biyos::test::equality;
using biyos::test::Quadratic;
using biyos::test::Row;

using Reals = std::vector<Real>;

constexpr Real kSolved = 9.0;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr std::size_t kFirst = 4;
constexpr std::size_t kSecond = 5;

const std::vector<Entry> kEquality{{0, 0, 1.0},
                                   {1, 1, 1.0},
                                   {2, 0, -1.0},
                                   {2, 1, -1.0},
                                   {2, 2, 0.0}};

Quadratic mixed()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = 1.0, .upper = 1.0}},
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = 0.0, .upper = 2.0}},
        {.function = {.linear = {1.0}, .quadratic = {}},
         .bound = {.lower = -kInfinity, .upper = 4.0}}};
    return {{.linear = {1.0}, .quadratic = {1.0}}, variables, rows};
}

std::vector<Entry> scaled(Real first, Real second)
{
    return {{0, 0, 1.0},
            {3, 0, -1.0},
            {4, 0, -1.0},
            {5, 0, -1.0},
            {1, 1, first},
            {4, 1, 1.0},
            {2, 2, second},
            {5, 2, 1.0},
            {3, 3, 0.0},
            {4, 4, 0.0},
            {5, 5, 0.0}};
}

class SlacksTest : public testing::Test
{
  protected:
    void recover(Quadratic problem, const std::vector<Entry> &entries)
    {
        const Form form = Form::build(problem, Lookup(options), timing);
        const Matrix matrix = assemble(static_cast<Index>(y.size()), entries);
        slacks.prepare(form, matrix.pattern());
        slacks.load(matrix.values());
        slacks.recover(b, y);
    }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Slacks slacks;
    Reals b{0.0, 2.0, 3.0, 0.0, 0.0, 0.0};
    Reals y{1.0, 4.0, 8.0, kSolved, kSolved, kSolved};
};

}

TEST_F(SlacksTest, Light)
{
    recover(mixed(), scaled(0.25, 0.5));
    EXPECT_EQ(y, (Reals{1.0, 4.0, 8.0, kSolved, 1.0, -1.0}));
}

TEST_F(SlacksTest, Heavy)
{
    recover(mixed(), scaled(4.0, 0.5));
    EXPECT_EQ(y, (Reals{1.0, 4.0, 8.0, kSolved, kSolved, -1.0}));
}

TEST_F(SlacksTest, Even)
{
    const Real below = std::nextafter(1.0, 0.0);
    recover(mixed(), scaled(1.0, below));
    EXPECT_EQ(y[kFirst], kSolved);
    EXPECT_EQ(y[kSecond], 3.0 - 8.0 * below);
}

TEST_F(SlacksTest, Tiny)
{
    const Real tiny = 1e-301;
    b[1] = tiny;
    b[2] = std::numeric_limits<Real>::denorm_min();
    recover(mixed(), scaled(0.0, 0.0));
    EXPECT_TRUE(identical(y[kFirst], tiny));
    EXPECT_TRUE(identical(y[kSecond], b[2]));
}

TEST_F(SlacksTest, Nonfinite)
{
    recover(mixed(), scaled(kInfinity, kNan));
    EXPECT_EQ(y[kFirst], kSolved);
    EXPECT_EQ(y[kSecond], kSolved);
}

TEST_F(SlacksTest, Coupled)
{
    std::vector<Entry> entries = scaled(0.25, 0.25);
    entries.push_back({1, 0, -0.5});
    entries.push_back({2, 0, -0.75});
    recover(mixed(), entries);
    EXPECT_EQ(y[kFirst], 1.5);
    EXPECT_EQ(y[kSecond], kSolved);
}

TEST_F(SlacksTest, Paired)
{
    std::vector<Entry> entries = scaled(0.25, 0.5);
    entries.push_back({2, 1, 0.25});
    recover(mixed(), entries);
    EXPECT_EQ(y[kFirst], -1.0);
    EXPECT_EQ(y[kSecond], -2.0);
}

TEST_F(SlacksTest, Reloaded)
{
    Quadratic problem = mixed();
    const Form form = Form::build(problem, Lookup(options), timing);
    const Matrix heavy = assemble(6, scaled(4.0, 4.0));
    const Matrix light = assemble(6, scaled(0.25, 0.5));
    slacks.prepare(form, heavy.pattern());
    slacks.load(heavy.values());
    slacks.load(light.values());
    slacks.recover(b, y);
    EXPECT_EQ(y, (Reals{1.0, 4.0, 8.0, kSolved, 1.0, -1.0}));
}

TEST_F(SlacksTest, Slackless)
{
    b = {1.0, 2.0, 3.0};
    y = {4.0, 5.0, kSolved};
    recover(equality(), kEquality);
    EXPECT_EQ(y, (Reals{4.0, 5.0, kSolved}));
}

TEST_F(SlacksTest, Resized)
{
    recover(mixed(), scaled(0.25, 0.5));
    b = {1.0, 2.0, 3.0};
    y = {4.0, 5.0, kSolved};
    recover(equality(), kEquality);
    EXPECT_EQ(y[2], kSolved);
}
