#include "basis.hpp"
#include "bounds.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "draws.hpp"
#include "growth.hpp"
#include "linalg/lu/lu.hpp"
#include "refusal.hpp"
#include "state.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Env;
using biyos::identical;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Deficiency;
using biyos::linalg::Logical;
using biyos::linalg::Lu;
using biyos::linalg::lu::Factors;
using biyos::linalg::lu::indices_of;
using biyos::linalg::lu::values_of;
using biyos::test::Agreement;
using biyos::test::agreement_of;
using biyos::test::Basis;
using biyos::test::basis_of;
using biyos::test::Column;
using biyos::test::Draw;
using biyos::test::Engine;
using biyos::test::factor_violations;
using biyos::test::gamma;
using biyos::test::growth_of;
using biyos::test::multiplier_violations;
using biyos::test::random_basis;
using biyos::test::random_vector;
using biyos::test::refusal;
using biyos::test::repaired;
using biyos::test::residual_violations;
using biyos::test::same;
using biyos::test::Solved;
using biyos::test::Term;
using biyos::test::transposed_agreement_of;
using biyos::test::transposed_growth_of;
using biyos::test::transposed_violations;

constexpr std::uint64_t kSeeds = 4;
constexpr Real kStore = 1.0;
constexpr std::uint64_t kShortSeed = 3;
constexpr Index kShortSize = 60;
constexpr Index kSizes[] = {1, 5, 20, 60};
constexpr Real kThresholds[] = {0.01, 0.5, 1.0};
constexpr Index kExtras = 4;
constexpr Index kSpread = 15;
constexpr Index kWide = 200;
constexpr Index kLong = 400;
constexpr Index kDense = 6;
constexpr Index kSparse = 2;
constexpr Offset kVisits = 5;
constexpr Real kConditionLimit = 0.5;
constexpr Real kTiny = 1e-10;
constexpr Real kVanishing = 1e-300;
constexpr Real kLarge = 1e10;
constexpr Real kTypical = 0.1;
constexpr Real kHalf = 0.5;
constexpr Real kLoose = 0.01;
constexpr Real kNear = 50.0;
constexpr Real kDominant = 100.0;
constexpr Real kHuge = 1e308;
constexpr Real kCoarse = 1e-4;
constexpr Real kFine = 1e-5;
constexpr Real kUlp = std::numeric_limits<Real>::epsilon();

class LuTest : public testing::Test
{
  protected:
    const Deficiency &factored(Lu &lu, const Basis &basis, Real u)
    {
        return lu.factor(basis.source(), basis.chosen, u, timing_);
    }
    Real small() const { return tolerances_.threshold<Option::PivotThresholdSmall>(); }
    void expect_bounds(const Basis &basis, Real u);
    void expect_solves(Lu &lu, const Basis &basis, const Deficiency &deficiency);
    void expect_agreement(Lu &lu, const Basis &basis);
    std::int64_t timed(std::string_view name) const;

    Env env_;
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
    Tolerances tolerances_{Lookup(env_.options())};
};

void LuTest::expect_solves(Lu &lu, const Basis &basis, const Deficiency &deficiency)
{
    Engine engine(basis.chosen.size());
    const Index size = basis.columns.height();
    const std::vector<Real> b = random_vector(engine, size);
    std::vector<Real> x = b;
    lu.solve(x);
    const Solved solved{.rhs = b, .solution = x};
    EXPECT_EQ(residual_violations(basis, lu.factors(), deficiency, solved), 0);
    std::vector<Real> y = b;
    lu.solve_transposed(y);
    const Solved transposed{.rhs = b, .solution = y};
    EXPECT_EQ(transposed_violations(basis, lu.factors(), deficiency, transposed), 0);
}

void LuTest::expect_agreement(Lu &lu, const Basis &basis)
{
    Engine engine(basis.chosen.size() + 1);
    const Index size = basis.columns.height();
    const std::vector<Real> b = random_vector(engine, size);
    std::vector<Real> x = b;
    lu.solve(x);
    const Solved solved{.rhs = b, .solution = x};
    const Agreement direct = agreement_of(basis, solved, growth_of(lu, x));
    EXPECT_LE(direct.condition * gamma(3 * size), kConditionLimit);
    EXPECT_EQ(direct.violations, 0);
    std::vector<Real> y = b;
    lu.solve_transposed(y);
    const Solved mirrored{.rhs = b, .solution = y};
    const Agreement transposed =
        transposed_agreement_of(basis, mirrored, transposed_growth_of(lu, y));
    EXPECT_LE(transposed.condition * gamma(3 * size), kConditionLimit);
    EXPECT_EQ(transposed.violations, 0);
}

void LuTest::expect_bounds(const Basis &basis, Real u)
{
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, u);
    EXPECT_TRUE(deficiency.rejected.empty());
    EXPECT_TRUE(deficiency.unpivoted.empty());
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
    EXPECT_EQ(multiplier_violations(lu.factors(), u), 0);
    expect_solves(lu, basis, deficiency);
    expect_agreement(lu, basis);
}

std::int64_t LuTest::timed(std::string_view name) const
{
    std::int64_t count = 0;
    for (const TimingTree::Node &node : tree_.nodes())
    {
        count += node.name == name ? node.count : 0;
    }
    return count;
}

std::vector<Index> sequence(Index size)
{
    std::vector<Index> result;
    for (Index t = 0; t < size; ++t)
    {
        result.push_back(t);
    }
    return result;
}

Basis singleton_row(Real corner)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = corner},
         Term{.row = 1, .value = 1.0},
         Term{.row = 2, .value = 1.0}},
        {Term{.row = 1, .value = 2.0}, Term{.row = 2, .value = 1.0}},
        {Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 3.0}},
    };
    return basis_of(3, columns, sequence(3));
}

Basis full_basis()
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 4.0}, Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 1.0}},
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 4.0}, Term{.row = 2, .value = 1.0}},
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 4.0}},
    };
    return basis_of(3, columns, sequence(3));
}

Basis twins()
{
    const Column column{Term{.row = 0, .value = 1.0}};
    return basis_of(2, {column, column}, sequence(2));
}

Basis overflowing_row()
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = kVanishing},
         Term{.row = 1, .value = kLarge},
         Term{.row = 2, .value = 1.0}},
        {Term{.row = 1, .value = 2.0}, Term{.row = 2, .value = 1.0}},
        {Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 3.0}},
    };
    return basis_of(3, columns, sequence(3));
}

Basis overflowed()
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 1.0}},
        {Term{.row = 0, .value = kHuge},
         Term{.row = 1, .value = -kHuge},
         Term{.row = 2, .value = 1.0}},
        {Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = kTiny}},
    };
    return basis_of(3, columns, sequence(3));
}

Basis deficient()
{
    const Column duplicate{Term{.row = 3, .value = 1.0}, Term{.row = 7, .value = 2.0}};
    const std::vector<Column> columns{
        duplicate,
        duplicate,
        {},
        {Term{.row = 4, .value = 4.0}},
        {Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 2.0}, Term{.row = 8, .value = 3.0}},
        {Term{.row = 1, .value = 4.0}, Term{.row = 2, .value = 5.0}, Term{.row = 8, .value = 7.0}},
        {Term{.row = 1, .value = 5.0}, Term{.row = 2, .value = 7.0}, Term{.row = 8, .value = 10.0}},
        {Term{.row = 5, .value = 2.0}, Term{.row = 6, .value = 1.0}},
        {Term{.row = 5, .value = 1.0}, Term{.row = 6, .value = 3.0}},
    };
    return basis_of(9, columns, sequence(9));
}

Basis mixed(std::vector<Index> chosen)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 2.0}, Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 3.0}},
        {Term{.row = 1, .value = 4.0}, Term{.row = 2, .value = 1.0}},
    };
    Basis basis = basis_of(3, columns, std::move(chosen));
    basis.logical = Logical::Negated;
    return basis;
}

Basis at_floor(Real small)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = small}},
        {Term{.row = 0, .value = 1.0}},
    };
    return basis_of(2, columns, sequence(2));
}

Basis freed(Real small)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}},
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = small}},
        {Term{.row = 1, .value = kLoose}, Term{.row = 2, .value = 1.0}},
    };
    return basis_of(3, columns, sequence(3));
}

Basis cancelled(Real tiny)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 2.0}, Term{.row = 2, .value = 3.0}},
        {Term{.row = 0, .value = 1.0},
         Term{.row = 1, .value = 1.0 + tiny},
         Term{.row = 2, .value = 1.0 + kNear * tiny}},
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 1.0}},
    };
    return basis_of(3, columns, sequence(3));
}

Basis permuted()
{
    std::vector<Column> columns;
    for (const Index row : {3, 0, 4, 1, 2})
    {
        columns.push_back({Term{.row = row, .value = 1.0 + row}});
    }
    return basis_of(5, columns, sequence(5));
}

Column column_of(Index position, std::vector<Index> rows)
{
    Column column;
    for (const Index row : rows)
    {
        column.push_back(Term{.row = row, .value = 1.0 + row + 2.0 * position});
    }
    return column;
}

Basis tied()
{
    const std::vector<Column> columns{
        column_of(0, {0, 3, 4}),
        column_of(1, {0, 2, 3, 4, 5}),
        column_of(2, {1, 2, 3, 4}),
        column_of(3, {1, 3, 4, 5}),
        column_of(4, {0, 1, 2, 5}),
        column_of(5, {3, 4}),
    };
    return basis_of(6, columns, sequence(6));
}

Basis paired(Index size)
{
    std::vector<Column> columns;
    for (Index j = 0; j < size; ++j)
    {
        const Index row = 2 * (j / 2);
        columns.push_back(column_of(j, {row, (row + 1) % size, (row + 7) % size}));
    }
    return basis_of(size, columns, sequence(size));
}

Basis shrunk()
{
    const std::vector<Column> columns{
        column_of(0, {0, 1}),
        column_of(1, {0, 1, 2, 3, 4}),
        column_of(2, {1, 5, 6}),
        column_of(3, {5, 6}),
        column_of(4, {2, 5, 6}),
        column_of(5, {3, 5, 6}),
        column_of(6, {4, 5, 6}),
    };
    return basis_of(7, columns, sequence(7));
}

Basis floored(Real small)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}},
        {Term{.row = 0, .value = 1.0},
         Term{.row = 1, .value = 4.0 * small},
         Term{.row = 2, .value = kHalf * small}},
        {Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 1.0}, Term{.row = 3, .value = 1.0}},
        {Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 2.0}, Term{.row = 3, .value = 3.0}},
    };
    return basis_of(4, columns, sequence(4));
}

Basis stale()
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}},
        {Term{.row = 0, .value = kDominant},
         Term{.row = 1, .value = 1.0},
         Term{.row = 2, .value = 1.0}},
        {Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 1.0}, Term{.row = 3, .value = 1.0}},
        {Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 2.0}, Term{.row = 3, .value = 3.0}},
    };
    return basis_of(4, columns, sequence(4));
}

Basis column_chain()
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}},
        {Term{.row = 0, .value = 1.0}, Term{.row = 2, .value = 1.0}},
        {Term{.row = 1, .value = 2.0}, Term{.row = 2, .value = 1.0}},
    };
    return basis_of(3, columns, sequence(3));
}

Basis row_chain()
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 1.0}},
        {Term{.row = 1, .value = kTiny}, Term{.row = 2, .value = 1.0}},
        {Term{.row = 2, .value = 1.0}, Term{.row = 3, .value = 1.0}},
        {Term{.row = 2, .value = 1.0}, Term{.row = 3, .value = 2.0}},
    };
    return basis_of(4, columns, sequence(4));
}

Basis triangle()
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 1.0}},
        {Term{.row = 1, .value = 1.0}},
    };
    return basis_of(2, columns, sequence(2));
}

TEST_F(LuTest, Random)
{
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        for (const Index size : kSizes)
        {
            for (const Real u : kThresholds)
            {
                SCOPED_TRACE("seed " + std::to_string(seed) + " size " + std::to_string(size) +
                             " u " + std::to_string(u));
                Engine engine(seed);
                expect_bounds(
                    random_basis(engine, Draw{.size = size, .extras = kExtras, .spread = 0}),
                    u);
            }
        }
    }
}

TEST_F(LuTest, Scaled)
{
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        for (const Real u : kThresholds)
        {
            SCOPED_TRACE("seed " + std::to_string(seed) + " u " + std::to_string(u));
            Engine engine(seed);
            const Draw draw{.size = 40, .extras = kExtras, .spread = kSpread};
            expect_bounds(random_basis(engine, draw), u);
        }
    }
}

TEST_F(LuTest, Grown)
{
    Engine engine(kSeeds);
    const Basis basis = random_basis(engine, Draw{.size = kWide, .extras = kDense, .spread = 0});
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    const Real start = static_cast<Real>(basis.columns.entries() + kWide);
    const Real enough = 2.0 * kWide * kWide + kWide;
    const auto doublings = static_cast<Index>(std::ceil(std::log2(enough / start)));
    EXPECT_GT(lu.growths(), 0);
    EXPECT_LE(lu.growths(), doublings);
    EXPECT_TRUE(deficiency.rejected.empty());
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
    EXPECT_EQ(multiplier_violations(lu.factors(), kTypical), 0);
    expect_solves(lu, basis, deficiency);
}

TEST_F(LuTest, Capacity)
{
    Engine engine(kSeeds);
    const Basis basis = random_basis(engine, Draw{.size = kWide, .extras = kDense, .spread = 0});
    Lu lu(tolerances_, kStore);
    factored(lu, basis, kTypical);
    factored(lu, basis, kTypical);
    EXPECT_EQ(lu.growths(), 0);
}

TEST_F(LuTest, OneShort)
{
    Engine engine(kShortSeed);
    const Basis basis =
        random_basis(engine, Draw{.size = kShortSize, .extras = kExtras, .spread = 0});
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    EXPECT_GT(lu.growths(), 0);
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
}

TEST_F(LuTest, Sized)
{
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        Engine engine(seed);
        const Draw draw{.size = kWide, .extras = kSparse, .spread = 0};
        const Basis basis = random_basis(engine, draw);
        Lu lu(tolerances_, kStore);
        const Deficiency &deficiency = factored(lu, basis, kTypical);
        EXPECT_EQ(lu.growths(), 0);
        EXPECT_TRUE(deficiency.rejected.empty());
        EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
    }
}

TEST_F(LuTest, TinyRow)
{
    const Basis basis = singleton_row(kTiny);
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kHalf);
    ASSERT_TRUE(deficiency.rejected.empty());
    const Factors &factors = lu.factors();
    EXPECT_EQ(factors.rows.front(), 0);
    EXPECT_EQ(factors.positions.front(), 0);
    EXPECT_TRUE(indices_of(factors.upper, 0).empty());
    for (const Real l : values_of(factors.lower, 0))
    {
        EXPECT_GT(std::abs(l), 1.0 / kHalf);
    }
    EXPECT_EQ(factor_violations(basis, factors, deficiency, small()), 0);
    EXPECT_EQ(multiplier_violations(factors, kHalf), 0);
    expect_solves(lu, basis, deficiency);
    expect_agreement(lu, basis);
}

TEST_F(LuTest, OverflowingRow)
{
    for (const Real u : kThresholds)
    {
        SCOPED_TRACE("u " + std::to_string(u));
        const Basis basis = overflowing_row();
        Lu lu(tolerances_, kStore);
        const Deficiency &deficiency = factored(lu, basis, u);
        EXPECT_EQ(deficiency.rejected, std::vector<Index>{0});
        EXPECT_EQ(deficiency.unpivoted, std::vector<Index>{0});
        for (const Real l : lu.factors().lower.values)
        {
            EXPECT_TRUE(std::isfinite(l));
        }
        EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
        expect_solves(lu, basis, deficiency);
    }
}

TEST_F(LuTest, Deficient)
{
    for (const Real u : {kTypical, kHalf})
    {
        SCOPED_TRACE("u " + std::to_string(u));
        const Basis basis = deficient();
        Lu lu(tolerances_, kStore);
        const Deficiency &deficiency = factored(lu, basis, u);
        EXPECT_EQ(deficiency.rejected, (std::vector<Index>{0, 2, 4}));
        EXPECT_EQ(deficiency.unpivoted, (std::vector<Index>{0, 2, 7}));
        EXPECT_EQ(lu.factors().pivots.size(), 6U);
        EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
        EXPECT_EQ(multiplier_violations(lu.factors(), u), 0);
        expect_solves(lu, basis, deficiency);
    }
}

TEST_F(LuTest, RejectedZero)
{
    const Basis basis = deficient();
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    std::vector<Real> x(9, 1.0);
    lu.solve(x);
    std::vector<Real> y(9, 1.0);
    lu.solve_transposed(y);
    for (const Index t : deficiency.rejected)
    {
        EXPECT_TRUE(identical(x[to_size(t)], 0.0));
    }
    for (const Index i : deficiency.unpivoted)
    {
        EXPECT_TRUE(identical(y[to_size(i)], 0.0));
    }
}

TEST_F(LuTest, Slack)
{
    const Basis basis = mixed({4, 2, 3});
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    EXPECT_TRUE(deficiency.rejected.empty());
    const Factors &factors = lu.factors();
    EXPECT_TRUE(factors.lower.indices.empty());
    EXPECT_TRUE(factors.upper.indices.empty());
    for (const Real pivot : factors.pivots)
    {
        EXPECT_TRUE(identical(pivot, -1.0));
    }
    const std::vector<Real> b{1.0, -2.0, 3.0};
    std::vector<Real> x = b;
    lu.solve(x);
    EXPECT_TRUE(identical(x[0], -b[2]));
    EXPECT_TRUE(identical(x[1], -b[0]));
    EXPECT_TRUE(identical(x[2], -b[1]));
}

TEST_F(LuTest, Mixed)
{
    const Basis basis = mixed({1, 2, 0});
    const Index width = basis.columns.width();
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    EXPECT_TRUE(deficiency.rejected.empty());
    const Factors &factors = lu.factors();
    for (std::size_t k = 0; k < factors.pivots.size(); ++k)
    {
        const bool logical = basis.chosen[to_size(factors.positions[k])] >= width;
        EXPECT_TRUE(!logical || indices_of(factors.lower, to_index(k)).empty());
    }
    for (const Index position : factors.upper.indices)
    {
        EXPECT_LT(basis.chosen[to_size(position)], width);
    }
    EXPECT_LE(factors.lower.indices.size() + factors.upper.indices.size(), basis.values.size());
    EXPECT_EQ(factor_violations(basis, factors, deficiency, small()), 0);
    expect_solves(lu, basis, deficiency);
    expect_agreement(lu, basis);
}

TEST_F(LuTest, DuplicateLogical)
{
    const Basis basis = mixed({3, 3, 1});
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    EXPECT_EQ(deficiency.rejected, std::vector<Index>{1});
    EXPECT_EQ(deficiency.unpivoted.size(), 1U);
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
    expect_solves(lu, basis, deficiency);
}

TEST_F(LuTest, AtFloor)
{
    const Basis basis = at_floor(small());
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    EXPECT_EQ(deficiency.rejected, std::vector<Index>{0});
    EXPECT_EQ(deficiency.unpivoted, std::vector<Index>{1});
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
}

TEST_F(LuTest, Freed)
{
    const Basis basis = freed(small());
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    EXPECT_EQ(deficiency.rejected, std::vector<Index>{1});
    EXPECT_EQ(deficiency.unpivoted, std::vector<Index>{2});
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
}

TEST_F(LuTest, ZeroColumn)
{
    const std::vector<Column> columns{{Term{.row = 0, .value = 0.0}},
                                      {Term{.row = 1, .value = 1.0}}};
    const Basis basis = basis_of(2, columns, sequence(2));
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    EXPECT_EQ(deficiency.rejected, std::vector<Index>{0});
    EXPECT_EQ(deficiency.unpivoted, std::vector<Index>{0});
    expect_solves(lu, basis, deficiency);
}

TEST_F(LuTest, Cancelled)
{
    const Basis basis = cancelled(std::exp2(std::floor(std::log2(small()))));
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kLoose);
    ASSERT_TRUE(deficiency.rejected.empty());
    EXPECT_EQ(lu.factors().rows, (std::vector<Index>{0, 2, 1}));
    EXPECT_EQ(lu.factors().positions, (std::vector<Index>{2, 1, 0}));
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
}

TEST_F(LuTest, Order)
{
    Lu lu(tolerances_, kStore);
    factored(lu, permuted(), kTypical);
    EXPECT_EQ(lu.factors().rows, (std::vector<Index>{0, 1, 2, 3, 4}));
    EXPECT_EQ(lu.factors().positions, (std::vector<Index>{1, 3, 4, 0, 2}));
    factored(lu, triangle(), kTypical);
    EXPECT_EQ(lu.factors().rows, (std::vector<Index>{1, 0}));
    EXPECT_EQ(lu.factors().positions, (std::vector<Index>{1, 0}));
}

TEST_F(LuTest, Requeued)
{
    Lu lu(tolerances_, kStore);
    factored(lu, column_chain(), kTypical);
    EXPECT_EQ(lu.factors().rows, (std::vector<Index>{0, 2, 1}));
    EXPECT_EQ(lu.factors().positions, (std::vector<Index>{0, 1, 2}));
    const Basis basis = row_chain();
    const Deficiency &deficiency = factored(lu, basis, kHalf);
    EXPECT_EQ(lu.factors().rows, (std::vector<Index>{0, 1, 2, 3}));
    EXPECT_EQ(lu.factors().positions, (std::vector<Index>{0, 1, 3, 2}));
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
}

TEST_F(LuTest, Shrunk)
{
    const Basis basis = shrunk();
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kLoose);
    ASSERT_TRUE(deficiency.rejected.empty());
    EXPECT_EQ(lu.factors().rows[1], 1);
    EXPECT_EQ(lu.factors().positions[1], 2);
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
}

TEST_F(LuTest, Floored)
{
    const Basis basis = floored(small());
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    ASSERT_TRUE(deficiency.rejected.empty());
    EXPECT_EQ(lu.factors().positions[1], 1);
    EXPECT_EQ(lu.factors().rows[1], 1);
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
}

TEST_F(LuTest, Stale)
{
    const Basis basis = stale();
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    ASSERT_TRUE(deficiency.rejected.empty());
    EXPECT_EQ(lu.factors().positions[1], 1);
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
}

TEST_F(LuTest, Tie)
{
    const Basis basis = tied();
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kLoose);
    EXPECT_EQ(lu.factors().rows.front(), 3);
    EXPECT_EQ(lu.factors().positions.front(), 5);
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
    EXPECT_EQ(multiplier_violations(lu.factors(), kLoose), 0);
}

TEST_F(LuTest, Scans)
{
    const Basis basis = paired(kLong);
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    const Offset scans = lu.scans();
    EXPECT_GT(scans, 0);
    EXPECT_LE(scans, kLong);
    EXPECT_EQ(factor_violations(basis, lu.factors(), deficiency, small()), 0);
    factored(lu, basis, kTypical);
    EXPECT_EQ(lu.scans(), scans);
}

TEST_F(LuTest, Built)
{
    Lu lu(tolerances_, kStore);
    factored(lu, basis_of(0, {}, {}), kTypical);
    EXPECT_EQ(lu.counts().built, 0);
    factored(lu, mixed({2, 3, 4}), kTypical);
    EXPECT_EQ(lu.counts().built, kVisits * 3);
    factored(lu, singleton_row(1.0), kTypical);
    EXPECT_EQ(lu.counts().built, kVisits * (7 + 3 + 4 + 1));
    factored(lu, full_basis(), kTypical);
    EXPECT_EQ(lu.counts().built, kVisits * (9 + 9 + 4 + 1));
    factored(lu, twins(), kTypical);
    lu.complete();
    EXPECT_EQ(lu.counts().built, kVisits * (2 + 1 + 1));
}

TEST_F(LuTest, Rounding)
{
    Lu lu(tolerances_, kStore);
    factored(lu, triangle(), kTypical);
    std::vector<Real> x{1.0, 1.0 + 2.0 * kUlp};
    lu.solve(x);
    EXPECT_TRUE(identical(x[1], 0.0));
    std::vector<Real> kept{1.0, 1.0 + 4.0 * kUlp};
    lu.solve(kept);
    EXPECT_TRUE(identical(kept[1], 4.0 * kUlp));
    std::vector<Real> y{1.0 + 2.0 * kUlp, 1.0};
    lu.solve_transposed(y);
    EXPECT_TRUE(identical(y[0], 0.0));
    std::vector<Real> zero{0.0, -0.0};
    lu.solve(zero);
    EXPECT_TRUE(identical(zero[1], 0.0));
}

TEST_F(LuTest, Overflow)
{
    Lu lu(tolerances_, kStore);
    factored(lu, triangle(), kTypical);
    const Real high = (std::numeric_limits<Real>::max)();
    std::vector<Real> x{kHuge, high};
    lu.solve(x);
    EXPECT_TRUE(identical(x[1], high - kHuge));
}

TEST_F(LuTest, NoiseOption)
{
    Env env;
    env.options().set_double(Option::FdNoise, kCoarse);
    Lu lu(Tolerances(Lookup(env.options())), kStore);
    factored(lu, triangle(), kTypical);
    std::vector<Real> x{1.0, 1.0 + kFine};
    lu.solve(x);
    EXPECT_GT(x[1], 0.0);
    std::vector<Real> y{1.0 + kFine, 1.0};
    lu.solve_transposed(y);
    EXPECT_GT(y[0], 0.0);
}

TEST_F(LuTest, Empty)
{
    const Basis basis = basis_of(0, {}, {});
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kTypical);
    EXPECT_TRUE(deficiency.rejected.empty());
    EXPECT_TRUE(deficiency.unpivoted.empty());
    EXPECT_TRUE(lu.factors().pivots.empty());
    std::vector<Real> x;
    lu.solve(x);
    lu.solve_transposed(x);
    EXPECT_TRUE(lu.complete().rejected.empty());
}

TEST_F(LuTest, Overflowed)
{
    const Basis basis = overflowed();
    Lu lu(tolerances_, kStore);
    const Deficiency &deficiency = factored(lu, basis, kHalf);
    EXPECT_EQ(deficiency.rejected, std::vector<Index>{1});
    EXPECT_EQ(deficiency.unpivoted, std::vector<Index>{2});
    for (const std::vector<Real> *values : {&lu.factors().lower.values, &lu.factors().upper.values})
    {
        for (const Real value : *values)
        {
            EXPECT_TRUE(std::isfinite(value));
        }
    }
    std::vector<Real> x(3, 1.0);
    lu.solve(x);
    EXPECT_TRUE(identical(x[1], 0.0));
}

TEST_F(LuTest, Completed)
{
    const std::vector<Basis> bases{deficient(),
                                   overflowed(),
                                   overflowing_row(),
                                   mixed({3, 3, 1}),
                                   freed(small())};
    for (std::size_t k = 0; k < bases.size(); ++k)
    {
        SCOPED_TRACE("basis " + std::to_string(k));
        Lu lu(tolerances_, kStore);
        const Deficiency pairs = factored(lu, bases[k], kHalf);
        EXPECT_EQ(lu.complete().rejected, pairs.rejected);
        EXPECT_TRUE(lu.complete().rejected.empty());
        const Basis basis = repaired(bases[k], pairs);
        const Deficiency none;
        EXPECT_EQ(lu.factors().pivots.size(), basis.chosen.size());
        EXPECT_EQ(factor_violations(basis, lu.factors(), none, small()), 0);
        expect_solves(lu, basis, none);
    }
}

TEST_F(LuTest, Unfactored)
{
    Lu lu(tolerances_, kStore);
    std::vector<Real> x;
    refusal([&] { lu.solve(x); });
    refusal([&] { lu.solve_transposed(x); });
    refusal([&] { lu.factors(); });
    refusal([&] { lu.complete(); });
}

TEST_F(LuTest, Repeat)
{
    Engine engine(1);
    const Basis basis = random_basis(engine, Draw{.size = 60, .extras = kExtras, .spread = 0});
    Lu reused(tolerances_, kStore);
    factored(reused, deficient(), kTypical);
    factored(reused, basis, kTypical);
    Lu fresh(tolerances_, kStore);
    factored(fresh, basis, kTypical);
    EXPECT_TRUE(same(reused.factors(), fresh.factors()));
    std::vector<Real> x = random_vector(engine, 60);
    std::vector<Real> y = x;
    reused.solve(x);
    fresh.solve(y);
    EXPECT_TRUE(same(x, y));
}

TEST_F(LuTest, Refused)
{
    const Basis basis = deficient();
    Lu lu(tolerances_, kStore);
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    for (const Real u : {0.0, -1.0, 1.5, nan})
    {
        refusal([&] { factored(lu, basis, u); });
    }
    std::vector<Index> shorter = basis.chosen;
    shorter.pop_back();
    refusal([&] { lu.factor(basis.source(), shorter, kTypical, timing_); });
    for (const Index bad : {-1, 18})
    {
        std::vector<Index> chosen = basis.chosen;
        chosen[0] = bad;
        refusal([&] { lu.factor(basis.source(), chosen, kTypical, timing_); });
    }
}

TEST_F(LuTest, RefusedValues)
{
    Basis infinite = mixed({0, 1, 3});
    infinite.values[1] = std::numeric_limits<Real>::infinity();
    Lu lu(tolerances_, kStore);
    refusal([&] { factored(lu, infinite, kTypical); });
    const std::vector<Column> twice{{Term{.row = 0, .value = 1.0}, Term{.row = 0, .value = 2.0}}};
    const Basis repeated = basis_of(1, twice, {0});
    refusal([&] { factored(lu, repeated, kTypical); });
    Basis shorter = mixed({0, 1, 3});
    shorter.values.pop_back();
    refusal([&] { factored(lu, shorter, kTypical); });
    factored(lu, deficient(), kTypical);
    std::vector<Real> x(3, 1.0);
    refusal([&] { lu.solve(x); });
    refusal([&] { lu.solve_transposed(x); });
}

TEST_F(LuTest, Timed)
{
    Lu lu(tolerances_, kStore);
    factored(lu, deficient(), kTypical);
    factored(lu, deficient(), kTypical);
    EXPECT_EQ(timed("lu"), 2);
}

}
