#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "held.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/dense/lapack.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Block;
using biyos::linalg::factor;
using biyos::linalg::Inertia;
using biyos::linalg::inertia_of;
using biyos::linalg::Ldl;
using biyos::linalg::ldl_for;
using biyos::linalg::reciprocal_condition;
using biyos::linalg::solve;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::linalg::work_length;
using biyos::linalg::Workspace;
using biyos::linalg::workspace_for;
using biyos::test::badly_scaled;
using biyos::test::held;
using biyos::test::indefinite;
using biyos::test::kMild;
using biyos::test::kSizes;
using biyos::test::kSpread;
using biyos::test::quasidefinite;
using biyos::test::refusal;
using biyos::test::singular;
using biyos::test::Sizes;
using biyos::test::System;

constexpr Sizes kSquare{.primal = 8, .dual = 8, .links = 2};
constexpr Sizes kBlocked{.primal = 100, .dual = 50, .links = 3};
constexpr std::uint64_t kSeeds = 6;
constexpr Index kCopies = 4;
constexpr Real kSmall = 0x1p-30;
constexpr Real kThreshold = 1.3;

class LdlTest : public testing::Test
{
  protected:
    Ldl factored(const Block &a);
    Inertia exact(const Block &a) { return inertia_of(factored(a), 0.0); }
    Inertia relative(const Block &a);
    bool close(Real a, Real b) const { return tolerances_.approx_equal(a, b); }
    void factor_into(const Block &a, Ldl &ldl, Workspace &work) { factor(a, ldl, work, timing_); }
    void solved(const Ldl &ldl, Block &b) { solve(ldl, b, timing_); }
    void panel_solved(const Ldl &ldl, Tile<Real> b) { solve(ldl, b, timing_); }
    Real estimate(const Ldl &ldl, Workspace &work)
    {
        return reciprocal_condition(ldl, work, timing_);
    }
    Real condition(const Block &a);
    void expect_solved(const Block &a);
    void expect_solved(const Block &a, const Ldl &ldl);
    std::int64_t timed(std::string_view name) const;

  private:
    Env env_;
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
    Tolerances tolerances_{Lookup(env_.options())};
};

Ldl LdlTest::factored(const Block &a)
{
    Ldl ldl = ldl_for(a.rows());
    Workspace work = workspace_for(a.rows());
    factor(a, ldl, work, timing_);
    return ldl;
}

Inertia LdlTest::relative(const Block &a)
{
    const Ldl ldl = factored(a);
    return inertia_of(ldl, kSmall * ldl.norm);
}

Real LdlTest::condition(const Block &a)
{
    const Ldl ldl = factored(a);
    Workspace work = workspace_for(a.rows());
    return estimate(ldl, work);
}

std::int64_t LdlTest::timed(std::string_view name) const
{
    std::int64_t count = 0;
    for (const TimingTree::Node &node : tree_.nodes())
    {
        count += node.name == name ? node.count : 0;
    }
    return count;
}

Ldl pivot(Real d)
{
    Block factors(1, 1);
    factors.at(0, 0) = d;
    return {.factors = factors, .subdiagonal = {0.0}, .pivots = {1}, .norm = 1.0};
}

Ldl pair(Real a, Real b, Real c)
{
    Block factors(2, 2);
    factors.at(0, 0) = a;
    factors.at(1, 1) = c;
    return {.factors = factors, .subdiagonal = {b, 0.0}, .pivots = {-1, -1}, .norm = 1.0};
}

Ldl split()
{
    Block factors(3, 3);
    factors.at(0, 0) = -2.0;
    factors.at(1, 1) = 2.0;
    factors.at(2, 2) = 3.0;
    return {.factors = factors, .subdiagonal = {0.0, 1.0, 0.0}, .pivots = {1, -2, -2}, .norm = 1.0};
}

Inertia counted(const Ldl &ldl, Real threshold = kThreshold)
{
    return inertia_of(ldl, threshold);
}

Block sides(Index n, Index count)
{
    Block b(n, count);
    for (Index j = 0; j < count; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            b.at(i, j) = 1.0 + static_cast<Real>((i * 7 + j * 3) % 11) / 4.0;
        }
    }
    return b;
}

Block product(const Block &a, const Block &x)
{
    Block y(a.rows(), x.columns());
    for (Index j = 0; j < x.columns(); ++j)
    {
        for (Index k = 0; k < a.columns(); ++k)
        {
            for (Index i = 0; i < a.rows(); ++i)
            {
                y.at(i, j) += a.at(i, k) * x.at(k, j);
            }
        }
    }
    return y;
}

void LdlTest::expect_solved(const Block &a)
{
    expect_solved(a, factored(a));
}

void LdlTest::expect_solved(const Block &a, const Ldl &ldl)
{
    const Block b = sides(a.rows(), 2);
    Block x = b;
    solved(ldl, x);
    const Block y = product(a, x);
    for (Index j = 0; j < b.columns(); ++j)
    {
        for (Index i = 0; i < b.rows(); ++i)
        {
            EXPECT_TRUE(close(y.at(i, j), b.at(i, j))) << i << " " << y.at(i, j);
        }
    }
}

std::string too_small(int reals, int indices, int columns)
{
    return "invalid argument: ldl: workspace of " + std::to_string(reals) + " reals and " +
           std::to_string(indices) + " indices is too small for " + std::to_string(columns) +
           " columns";
}

Block symmetric(Index n, std::initializer_list<Real> lower)
{
    Block a(n, n);
    auto value = lower.begin();
    for (Index j = 0; j < n; ++j)
    {
        for (Index i = j; i < n; ++i)
        {
            a.at(i, j) = *value;
            a.at(j, i) = *value;
            ++value;
        }
    }
    return a;
}

Block scaled_block(int power)
{
    return symmetric(2, {std::ldexp(0.1, power), std::ldexp(3.0, power), std::ldexp(0.2, power)});
}

Ldl scaled_pair(int power)
{
    const Block a = scaled_block(power);
    return pair(a.at(0, 0), a.at(1, 0), a.at(1, 1));
}

}

TEST_F(LdlTest, Quasidefinite)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = quasidefinite(seed, kSizes);
        EXPECT_EQ(exact(system.dense), system.inertia);
        EXPECT_EQ(exact(badly_scaled(system, seed, kSpread).dense), system.inertia);
    }
}

TEST_F(LdlTest, Indefinite)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = indefinite(seed, kSizes);
        EXPECT_EQ(exact(system.dense), system.inertia);
        EXPECT_EQ(exact(badly_scaled(system, seed, kSpread).dense), system.inertia);
        const System square = indefinite(seed, kSquare);
        EXPECT_EQ(exact(square.dense), square.inertia);
        EXPECT_EQ(exact(badly_scaled(square, seed, kSpread).dense), square.inertia);
    }
}

TEST_F(LdlTest, Singular)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = singular(seed, kSizes, kCopies);
        const Inertia found = relative(system.dense);
        EXPECT_EQ(found, system.inertia);
        EXPECT_EQ(found.rank(), kSizes.primal + kSizes.dual - kCopies);
        const System lost = singular(seed, {.primal = 6, .dual = 8, .links = 2}, 2);
        EXPECT_EQ(relative(lost.dense).rank(), 12);
    }
}

TEST_F(LdlTest, Small)
{
    EXPECT_EQ(exact(Block(0, 0)), (Inertia{.positive = 0, .negative = 0, .zero = 0}));
    EXPECT_EQ(exact(symmetric(1, {-2.0})), (Inertia{.positive = 0, .negative = 1, .zero = 0}));
    EXPECT_EQ(exact(symmetric(1, {0.0})), (Inertia{.positive = 0, .negative = 0, .zero = 1}));
    const Sizes tiny{.primal = 1, .dual = 1, .links = 2};
    const System system = indefinite(1, tiny);
    EXPECT_EQ(exact(system.dense), system.inertia);
}

TEST_F(LdlTest, Pairs)
{
    const Block swap = symmetric(2, {0.0, 1.0, 0.0});
    const Ldl ldl = factored(swap);
    EXPECT_LT(ldl.pivots[0], 0);
    EXPECT_EQ(inertia_of(ldl, 0.0), (Inertia{.positive = 1, .negative = 1, .zero = 0}));
    EXPECT_EQ(exact(symmetric(2, {0.1, 3.0, 0.2})),
              (Inertia{.positive = 1, .negative = 1, .zero = 0}));
    EXPECT_EQ(exact(symmetric(2, {-0.2, 3.0, -0.1})),
              (Inertia{.positive = 1, .negative = 1, .zero = 0}));
    EXPECT_EQ(exact(symmetric(3, {4.0, 0.0, 0.0, 0.0, 1.0, 0.0})),
              (Inertia{.positive = 2, .negative = 1, .zero = 0}));
}

TEST_F(LdlTest, Floor)
{
    EXPECT_EQ(counted(pivot(1.0)), (Inertia{.positive = 0, .negative = 0, .zero = 1}));
    EXPECT_EQ(counted(pivot(-2.0)), (Inertia{.positive = 0, .negative = 1, .zero = 0}));
    EXPECT_EQ(counted(pair(2.0, 1.0, 3.0)), (Inertia{.positive = 2, .negative = 0, .zero = 0}));
    EXPECT_EQ(counted(pair(-2.0, 1.0, -3.0)), (Inertia{.positive = 0, .negative = 2, .zero = 0}));
    EXPECT_EQ(counted(pair(1.0, 2.0, 4.0)), (Inertia{.positive = 1, .negative = 0, .zero = 1}));
    EXPECT_EQ(counted(pair(0.0, 2.0, 0.0)), (Inertia{.positive = 1, .negative = 1, .zero = 0}));
    EXPECT_EQ(counted(pair(0.0, 1.0, 0.0)), (Inertia{.positive = 0, .negative = 0, .zero = 2}));
    const Ldl nearly = pair(-1.0, 0x1.0000000000001p+1, -4.0);
    EXPECT_EQ(counted(nearly, 0x1.cp-52), (Inertia{.positive = 0, .negative = 1, .zero = 1}));
    Ldl wide = pivot(1.0);
    wide.norm = 4.0;
    EXPECT_EQ(counted(wide, 0.5), (Inertia{.positive = 1, .negative = 0, .zero = 0}));
}

TEST_F(LdlTest, Zeros)
{
    std::vector<Index> zeros{7};
    EXPECT_EQ(inertia_of(pivot(-2.0), kThreshold, zeros).negative, 1);
    EXPECT_TRUE(zeros.empty());
    inertia_of(pivot(1.0), kThreshold, zeros);
    EXPECT_EQ(zeros, (std::vector<Index>{0}));
    inertia_of(pair(1.0, 2.0, 4.0), kThreshold, zeros);
    EXPECT_EQ(zeros, (std::vector<Index>{1}));
    inertia_of(pair(0.0, 1.0, 0.0), kThreshold, zeros);
    EXPECT_EQ(zeros, (std::vector<Index>{0, 1}));
    Block factors(3, 3);
    factors.at(1, 1) = 1.0;
    factors.at(2, 2) = 4.0;
    const Ldl mixed{.factors = factors,
                    .subdiagonal = {0.0, 2.0, 0.0},
                    .pivots = {1, -2, -2},
                    .norm = 1.0};
    EXPECT_EQ(inertia_of(mixed, kThreshold, zeros),
              (Inertia{.positive = 1, .negative = 0, .zero = 2}));
    EXPECT_EQ(zeros, (std::vector<Index>{0, 2}));
    const System system = singular(1, kSizes, kCopies);
    const Ldl ldl = factored(system.dense);
    EXPECT_EQ(inertia_of(ldl, kSmall * ldl.norm, zeros), system.inertia);
    EXPECT_EQ(zeros.size(), to_size(kCopies));
}

TEST_F(LdlTest, Scaled)
{
    std::vector<Index> zeros;
    const std::vector<Real> one{kThreshold};
    const std::vector<Real> twice{2.0};
    EXPECT_EQ(inertia_of(pivot(1.0), {.floors = one, .scale = twice}, zeros),
              (Inertia{.positive = 1, .negative = 0, .zero = 0}));
    const std::vector<Real> half{0.5};
    EXPECT_EQ(inertia_of(pivot(-2.0), {.floors = one, .scale = half}, zeros),
              (Inertia{.positive = 0, .negative = 0, .zero = 1}));
    EXPECT_EQ(zeros, (std::vector<Index>{0}));
    const std::vector<Real> three(3, kThreshold);
    const std::vector<Real> spread{1.0, 2.0, 0.5};
    EXPECT_EQ(inertia_of(split(), {.floors = three, .scale = spread}, zeros),
              (Inertia{.positive = 1, .negative = 1, .zero = 1}));
    EXPECT_EQ(zeros, (std::vector<Index>{2}));
    EXPECT_EQ(inertia_of(split(), {.floors = three}, zeros),
              (Inertia{.positive = 2, .negative = 1, .zero = 0}));
    EXPECT_EQ(refusal([&] { inertia_of(pivot(1.0), {.floors = one, .scale = spread}, zeros); }),
              "invalid argument: inertia: scale has 3 entries for 1 pivots");
}

TEST_F(LdlTest, Floors)
{
    std::vector<Index> zeros;
    const std::vector<Real> first{3.0, 1.0, 1.0};
    EXPECT_EQ(inertia_of(split(), {.floors = first}, zeros),
              (Inertia{.positive = 2, .negative = 0, .zero = 1}));
    EXPECT_EQ(zeros, (std::vector<Index>{0}));
    const Inertia lifted{.positive = 1, .negative = 1, .zero = 1};
    const std::vector<Real> last{1.0, 1.0, 1.5};
    EXPECT_EQ(inertia_of(split(), {.floors = last}, zeros), lifted);
    EXPECT_EQ(zeros, (std::vector<Index>{2}));
    const std::vector<Real> middle{1.0, 1.5, 1.0};
    EXPECT_EQ(inertia_of(split(), {.floors = middle}, zeros), lifted);
    EXPECT_EQ(zeros, (std::vector<Index>{2}));
}

TEST_F(LdlTest, FloorRefusal)
{
    std::vector<Index> zeros;
    const std::vector<Real> three(3, kThreshold);
    EXPECT_EQ(refusal([&] { inertia_of(pivot(1.0), {.floors = three}, zeros); }),
              "invalid argument: inertia: floors has 3 entries for 1 pivots");
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const std::vector<Real> holed{1.0, nan, 1.0};
    EXPECT_EQ(refusal([&] { inertia_of(split(), {.floors = holed}, zeros); }),
              "invalid argument: inertia: threshold nan is not a nonnegative number");
    EXPECT_EQ(refusal([] { inertia_of(ldl_for(0), -1.0); }),
              "invalid argument: inertia: threshold -1 is not a nonnegative number");
}

TEST_F(LdlTest, Extremes)
{
    const Inertia mixed{.positive = 1, .negative = 1, .zero = 0};
    EXPECT_EQ(counted(scaled_pair(520), 0.0), mixed);
    EXPECT_EQ(counted(scaled_pair(-540), 0.0), mixed);
    EXPECT_EQ(counted(scaled_pair(1000), 0.0), mixed);
    EXPECT_EQ(counted(scaled_pair(-1000), 0.0), mixed);
    EXPECT_EQ(counted(pair(0.0, 0.0, 0.0), 0.0),
              (Inertia{.positive = 0, .negative = 0, .zero = 2}));
    EXPECT_EQ(exact(scaled_block(520)), mixed);
    EXPECT_EQ(exact(scaled_block(-540)), mixed);
    const Real huge = std::ldexp(1.0, 1023);
    const Real tiny = std::ldexp(1.0, -30);
    EXPECT_EQ(counted(pair(-huge, tiny, tiny), 0.0), mixed);
    EXPECT_EQ(counted(pair(tiny, -huge, tiny), 0.0), mixed);
    EXPECT_EQ(counted(pair(tiny, tiny, -huge), 0.0), mixed);
}

TEST_F(LdlTest, Nan)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_EQ(counted(pivot(nan), 0.0), (Inertia{.positive = 0, .negative = 0, .zero = 1}));
    EXPECT_EQ(counted(pair(nan, 1.0, 3.0)), (Inertia{.positive = 0, .negative = 0, .zero = 2}));
    const Block a = symmetric(3, {nan, 0.0, 0.0, -2.0, 0.0, 3.0});
    EXPECT_TRUE(std::isnan(factored(a).norm));
    EXPECT_EQ(refusal([&] { relative(a); }),
              "invalid argument: inertia: threshold nan is not a nonnegative number");
}

TEST_F(LdlTest, Threshold)
{
    const Ldl ldl = pivot(-0.5);
    EXPECT_EQ(refusal([&] { inertia_of(ldl, -1.0); }),
              "invalid argument: inertia: threshold -1 is not a nonnegative number");
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_EQ(refusal([&] { inertia_of(ldl, nan); }),
              "invalid argument: inertia: threshold nan is not a nonnegative number");
    EXPECT_EQ(counted(ldl, -0.0), (Inertia{.positive = 0, .negative = 1, .zero = 0}));
}

TEST_F(LdlTest, Norm)
{
    EXPECT_TRUE(close(factored(symmetric(2, {1.0, -2.0, 3.0})).norm, 5.0));
    EXPECT_TRUE(close(factored(Block(0, 0)).norm, 0.0));
}

TEST_F(LdlTest, Rank)
{
    EXPECT_EQ((Inertia{.positive = 3, .negative = 2, .zero = 4}).rank(), 5);
    const Block rank_one = symmetric(2, {1.0, 1.0, 1.0});
    EXPECT_EQ(relative(rank_one), (Inertia{.positive = 1, .negative = 0, .zero = 1}));
    EXPECT_EQ(exact(rank_one).rank(), 1);
}

TEST_F(LdlTest, Solve)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = indefinite(seed, kSizes);
        expect_solved(system.dense);
        expect_solved(badly_scaled(system, seed, kMild).dense);
        expect_solved(quasidefinite(seed, kSizes).dense);
        expect_solved(indefinite(seed, kSquare).dense);
    }
    expect_solved(symmetric(2, {0.0, 1.0, 0.0}));
    expect_solved(symmetric(3, {4.0, 0.0, 0.0, 0.0, 1.0, 0.0}));
}

TEST_F(LdlTest, Sides)
{
    const Ldl ldl = factored(symmetric(2, {2.0, 0.0, 4.0}));
    Block b(2, 3);
    b.at(0, 2) = 6.0;
    b.at(1, 2) = 8.0;
    solved(ldl, b);
    EXPECT_TRUE(close(b.at(0, 2), 3.0));
    EXPECT_TRUE(close(b.at(1, 2), 2.0));
    EXPECT_TRUE(close(b.at(0, 0), 0.0));
    Block single(1, 2);
    single.at(0, 1) = 6.0;
    solved(factored(symmetric(1, {2.0})), single);
    EXPECT_TRUE(close(single.at(0, 1), 3.0));
    Block none(0, 2);
    solved(factored(Block(0, 0)), none);
    EXPECT_EQ(none.columns(), 2);
}

TEST_F(LdlTest, Panel)
{
    const System system = indefinite(1, kSizes);
    const Index n = system.dense.rows();
    const Ldl ldl = factored(system.dense);
    const Block b = sides(n, 5);
    Block x = b;
    panel_solved(ldl, tile_of(x).part(0, 1, {n, 3}));
    Block middle(n, 3);
    for (Index j = 0; j < 3; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            middle.at(i, j) = x.at(i, j + 1);
        }
    }
    EXPECT_EQ(held(std::as_const(x).column(0)), held(b.column(0)));
    EXPECT_EQ(held(std::as_const(x).column(4)), held(b.column(4)));
    const Block y = product(system.dense, middle);
    for (Index j = 0; j < 3; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            EXPECT_TRUE(close(y.at(i, j), b.at(i, j + 1))) << i << " " << j;
        }
    }
    Block none(n, 0);
    panel_solved(ldl, tile_of(none));
    Block wrong(n + 1, 1);
    EXPECT_EQ(refusal([&] { panel_solved(ldl, tile_of(wrong)); }),
              "invalid argument: ldl: right side of " + std::to_string(n + 1) + " rows against " +
                  std::to_string(n) + " columns");
}

TEST_F(LdlTest, Stride)
{
    const System system = indefinite(1, kSizes);
    const Index n = system.dense.rows();
    const Ldl ldl = factored(system.dense);
    const Block b = sides(n + 2, 2);
    Block x = b;
    panel_solved(ldl, tile_of(x).part(1, 0, {n, 2}));
    Block inner(n, 2);
    for (Index j = 0; j < 2; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            inner.at(i, j) = b.at(i + 1, j);
        }
    }
    solved(ldl, inner);
    for (Index j = 0; j < 2; ++j)
    {
        EXPECT_EQ(x.at(0, j), b.at(0, j));
        EXPECT_EQ(x.at(n + 1, j), b.at(n + 1, j));
        for (Index i = 0; i < n; ++i)
        {
            EXPECT_TRUE(close(x.at(i + 1, j), inner.at(i, j))) << i << " " << j;
        }
    }
}

TEST_F(LdlTest, Condition)
{
    EXPECT_TRUE(close(condition(symmetric(2, {4.0, 0.0, 0x1p-10})), 0x1p-12));
    EXPECT_TRUE(close(condition(symmetric(2, {0.0, 2.0, 0.0})), 1.0));
    EXPECT_TRUE(close(condition(Block(0, 0)), 1.0));
    EXPECT_TRUE(close(condition(symmetric(2, {1.0, 0.0, 0.0})), 0.0));
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const Real estimate = condition(indefinite(seed, kSizes).dense);
        EXPECT_GT(estimate, kSmall);
        EXPECT_LE(estimate, 1.0);
    }
}

TEST_F(LdlTest, Blocked)
{
    const Index n = kBlocked.primal + kBlocked.dual;
    EXPECT_GT(workspace_for(n).reals.size(), 2 * to_size(n));
    for (std::uint64_t seed = 1; seed <= 2; ++seed)
    {
        const System system = indefinite(seed, kBlocked);
        EXPECT_EQ(exact(system.dense), system.inertia);
        EXPECT_EQ(exact(badly_scaled(system, seed, kSpread).dense), system.inertia);
        expect_solved(system.dense);
    }
}

TEST_F(LdlTest, Reuse)
{
    const Index n = kBlocked.primal + kBlocked.dual;
    Ldl ldl = ldl_for(n);
    Workspace work = workspace_for(n);
    const Real *factors = ldl.factors.values().data();
    const Real *reals = work.reals.data();
    const Real *subdiagonal = ldl.subdiagonal.data();
    const Index *pivots = ldl.pivots.data();
    for (std::uint64_t seed = 1; seed <= 2; ++seed)
    {
        const System system = indefinite(seed, kBlocked);
        factor_into(system.dense, ldl, work);
        EXPECT_EQ(inertia_of(ldl, 0.0), system.inertia);
        expect_solved(system.dense, ldl);
        EXPECT_GT(estimate(ldl, work), kSmall);
    }
    const System small = quasidefinite(1, kSizes);
    factor_into(small.dense, ldl, work);
    EXPECT_EQ(inertia_of(ldl, 0.0), small.inertia);
    expect_solved(small.dense, ldl);
    EXPECT_EQ(ldl.subdiagonal.size(), to_size(small.dense.rows()));
    EXPECT_EQ(ldl.pivots.size(), to_size(small.dense.rows()));
    EXPECT_EQ(ldl.factors.values().data(), factors);
    EXPECT_EQ(work.reals.data(), reals);
    EXPECT_EQ(ldl.subdiagonal.data(), subdiagonal);
    EXPECT_EQ(ldl.pivots.data(), pivots);
}

TEST_F(LdlTest, Least)
{
    Ldl ldl = ldl_for(2);
    Workspace least{.reals = std::vector<Real>(4), .indices = std::vector<Index>(2)};
    factor_into(symmetric(2, {4.0, 0.0, 0x1p-10}), ldl, least);
    EXPECT_EQ(inertia_of(ldl, 0.0), (Inertia{.positive = 2, .negative = 0, .zero = 0}));
    EXPECT_TRUE(close(estimate(ldl, least), 0x1p-12));
}

TEST_F(LdlTest, Fresh)
{
    const Ldl fresh = ldl_for(3);
    EXPECT_EQ(fresh.pivots, (std::vector<Index>{1, 2, 3}));
    EXPECT_EQ(inertia_of(fresh, 0.0), (Inertia{.positive = 0, .negative = 0, .zero = 3}));
    Block b = sides(3, 1);
    solved(fresh, b);
    for (Index i = 0; i < b.rows(); ++i)
    {
        EXPECT_FALSE(std::isfinite(b.at(i, 0))) << i;
    }
    Workspace work = workspace_for(3);
    EXPECT_TRUE(close(estimate(fresh, work), 0.0));
}

TEST_F(LdlTest, Timed)
{
    factored(symmetric(1, {1.0}));
    EXPECT_EQ(timed("factor"), 1);
    Block b(1, 1);
    solved(factored(symmetric(1, {1.0})), b);
    EXPECT_EQ(timed("solve"), 1);
    condition(symmetric(1, {1.0}));
    EXPECT_EQ(timed("condition"), 1);
}

TEST_F(LdlTest, Refusal)
{
    EXPECT_EQ(refusal([this] { factored(Block(3, 2)); }),
              "invalid argument: ldl: matrix of 3 rows and 2 columns is not square");
    const Ldl ldl = factored(Block(2, 2));
    Block wrong(3, 1);
    EXPECT_EQ(refusal([&] { solved(ldl, wrong); }),
              "invalid argument: ldl: right side of 3 rows against 2 columns");
    Ldl two = ldl_for(2);
    Workspace none;
    EXPECT_EQ(refusal([&] { factor_into(Block(2, 2), two, none); }), too_small(0, 0, 2));
    EXPECT_EQ(refusal([&] { estimate(ldl, none); }), too_small(0, 0, 2));
    Ldl empty = ldl_for(0);
    EXPECT_EQ(refusal([&] { factor_into(Block(0, 0), empty, none); }), too_small(0, 0, 0));
    Workspace few{.reals = std::vector<Real>(3), .indices = std::vector<Index>(2)};
    EXPECT_EQ(refusal([&] { estimate(ldl, few); }), too_small(3, 2, 2));
    Workspace narrow{.reals = std::vector<Real>(4), .indices = std::vector<Index>(1)};
    EXPECT_EQ(refusal([&] { estimate(ldl, narrow); }), too_small(4, 1, 2));
}

TEST(LapackTest, Length)
{
    const Index most = (std::numeric_limits<Index>::max)();
    EXPECT_EQ(work_length(0), 0);
    EXPECT_EQ(work_length(7), 7);
    EXPECT_EQ(work_length(to_size(most)), most);
    EXPECT_EQ(work_length(std::size_t{1} << 31U), most);
    EXPECT_EQ(work_length((std::size_t{1} << 32U) - 1), most);
}
