#include "simplex/basis/repair.hpp"

#include "bases.hpp"
#include "basis.hpp"
#include "core/basis/status.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "draws.hpp"
#include "refusal.hpp"
#include "setting.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::kInfinity;
using biyos::Real;
using biyos::to_size;
using biyos::basis::Status;
using biyos::linalg::Deficiency;
using biyos::simplex::Basis;
using biyos::simplex::Bounds;
using biyos::simplex::Factor;
using biyos::simplex::fitted;
using biyos::simplex::kVacant;
using biyos::simplex::Matrix;
using biyos::simplex::repair;
using biyos::simplex::Swap;
using biyos::test::below;
using biyos::test::Column;
using biyos::test::dyadic;
using biyos::test::Engine;
using biyos::test::expect_solves;
using biyos::test::failure;
using biyos::test::held;
using biyos::test::matrix_of;
using biyos::test::Setting;
using biyos::test::statuses_of;
using biyos::test::Term;
using biyos::test::view_of;

using Given = std::vector<std::optional<Status>>;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kThreshold = 0.1;
constexpr Index kSize = 12;
constexpr std::uint64_t kSeeds = 40;

struct Resting
{
    Real lower;
    Real upper;
    std::optional<Status> given;
    Status expected;
};

struct Nearest
{
    Real lower;
    Real upper;
    Real value;
    Status expected;
};

struct Problem
{
    Matrix columns;
    Bounds bounds;
    Given statuses;
    std::vector<Real> values;
};

struct Outcome
{
    std::vector<Status> statuses;
    std::vector<Index> header;
    std::vector<Swap> swaps;
};

Bounds boxes(Index variables)
{
    return Bounds{.lower = std::vector<Real>(to_size(variables), 0.0),
                  .upper = std::vector<Real>(to_size(variables), 1.0),
                  .allowances = {}};
}

Matrix dependent()
{
    const Column first{Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 2.0}};
    const Column twice{Term{.row = 0, .value = 2.0}, Term{.row = 1, .value = 4.0}};
    const Column third{Term{.row = 2, .value = 3.0}};
    return matrix_of(3, {first, twice, third});
}

Column random_column(Engine &engine)
{
    Column column;
    for (Index i = 0; i < kSize; ++i)
    {
        if (below(engine, 4) == 0)
        {
            column.push_back(Term{.row = i, .value = dyadic(engine)});
        }
    }
    return column;
}

Matrix singular_matrix(Engine &engine)
{
    std::vector<Column> columns;
    for (Index j = 0; j < kSize; ++j)
    {
        const bool copied = j > 0 && below(engine, 3) == 0;
        const Index source = copied ? below(engine, j) : 0;
        columns.push_back(copied ? columns[to_size(source)] : random_column(engine));
    }
    return matrix_of(kSize, columns);
}

std::optional<Status> random_status(Engine &engine)
{
    constexpr std::array kStatuses{Status::Basic, Status::Lower, Status::Upper, Status::Zero};
    const Index drawn = below(engine, 6);
    if (drawn == 5)
    {
        return std::nullopt;
    }
    return kStatuses[to_size(drawn % 4)];
}

Problem random_problem(std::uint64_t seed)
{
    Engine engine(seed);
    Problem problem{
        .columns = singular_matrix(engine),
        .bounds = {},
        .statuses = {},
        .values = {},
    };
    for (Index j = 0; j < 2 * kSize; ++j)
    {
        const Real lower = dyadic(engine);
        problem.bounds.lower.push_back(below(engine, 3) == 0 ? -kInfinity : lower);
        problem.bounds.upper.push_back(below(engine, 3) == 0 ? kInfinity : lower + 1.0);
        problem.values.push_back(2.0 * dyadic(engine));
        problem.statuses.push_back(random_status(engine));
    }
    return problem;
}

Index structurals(const Basis &basis, const Matrix &columns)
{
    Index count = 0;
    for (const Index j : basis.header())
    {
        count += j != kVacant && j < columns.pattern.width() ? 1 : 0;
    }
    return count;
}

Outcome repaired(Setting &setting, const Problem &problem)
{
    const Bounds &bounds = problem.bounds;
    Basis basis = fitted(bounds, kSize, {.statuses = problem.statuses, .values = problem.values});
    Factor factor(problem.columns, setting.tolerances, kThreshold);
    const Deficiency deficiency = factor.refactor(basis, setting.timing);
    const std::vector<Swap> swaps = repair(basis, deficiency, bounds, problem.values);
    expect_solves(factor.lu(), view_of(problem.columns, basis));
    return Outcome{.statuses = statuses_of(basis), .header = held(basis), .swaps = swaps};
}

bool matches(Real lower, Real upper, Status status)
{
    switch (status)
    {
    case Status::Basic:
        return true;
    case Status::Lower:
        return lower > -kInfinity;
    case Status::Upper:
        return upper < kInfinity;
    case Status::Zero:
        return !(lower > -kInfinity) && !(upper < kInfinity);
    }
    return false;
}

class RepairTest : public testing::Test
{
  protected:
    Setting setting_;
};

}

TEST_F(RepairTest, Bounds)
{
    constexpr Status kBasic = Status::Basic;
    constexpr Status kLower = Status::Lower;
    constexpr Status kUpper = Status::Upper;
    constexpr Status kZero = Status::Zero;
    const std::vector<Resting> cases{
        {.lower = 0.0, .upper = 1.0, .given = kUpper, .expected = kUpper},
        {.lower = 0.0, .upper = 1.0, .given = kLower, .expected = kLower},
        {.lower = 1.0, .upper = 2.0, .given = kZero, .expected = kLower},
        {.lower = -2.0, .upper = -1.0, .given = kZero, .expected = kUpper},
        {.lower = -2.0, .upper = 1.0, .given = std::nullopt, .expected = kUpper},
        {.lower = -1.0, .upper = 1.0, .given = std::nullopt, .expected = kLower},
        {.lower = 3.0, .upper = 3.0, .given = kUpper, .expected = kLower},
        {.lower = 3.0, .upper = 3.0, .given = std::nullopt, .expected = kLower},
        {.lower = 1.0, .upper = kInfinity, .given = kUpper, .expected = kLower},
        {.lower = 1.0, .upper = kInfinity, .given = kZero, .expected = kLower},
        {.lower = -kInfinity, .upper = 1.0, .given = kLower, .expected = kUpper},
        {.lower = -kInfinity, .upper = 1.0, .given = std::nullopt, .expected = kUpper},
        {.lower = -kInfinity, .upper = kInfinity, .given = kLower, .expected = kZero},
        {.lower = -kInfinity, .upper = kInfinity, .given = kUpper, .expected = kZero},
        {.lower = -kInfinity, .upper = kInfinity, .given = kZero, .expected = kZero},
        {.lower = -kInfinity, .upper = kInfinity, .given = std::nullopt, .expected = kZero},
        {.lower = -kInfinity, .upper = kInfinity, .given = kBasic, .expected = kBasic},
    };
    for (std::size_t k = 0; k < cases.size(); ++k)
    {
        SCOPED_TRACE("case " + std::to_string(k));
        const Bounds bounds{.lower = {cases[k].lower}, .upper = {cases[k].upper}, .allowances = {}};
        const Given statuses{cases[k].given};
        const Basis basis = fitted(bounds, 1, {.statuses = statuses});
        EXPECT_EQ(basis.statuses()[0], cases[k].expected);
    }
}

TEST_F(RepairTest, Nearest)
{
    const std::vector<Nearest> cases{
        {.lower = 0.0, .upper = 4.0, .value = 1.0, .expected = Status::Lower},
        {.lower = 0.0, .upper = 4.0, .value = 2.0, .expected = Status::Lower},
        {.lower = 0.0, .upper = 4.0, .value = 3.0, .expected = Status::Upper},
        {.lower = 0.0, .upper = 4.0, .value = 9.0, .expected = Status::Upper},
        {.lower = 0.0, .upper = 4.0, .value = kInfinity, .expected = Status::Upper},
        {.lower = 0.0, .upper = 4.0, .value = -kInfinity, .expected = Status::Lower},
        {.lower = 0.0, .upper = 4.0, .value = kNan, .expected = Status::Lower},
        {.lower = 0.0, .upper = kInfinity, .value = 9.0, .expected = Status::Lower},
        {.lower = -kInfinity, .upper = 4.0, .value = -9.0, .expected = Status::Upper},
        {.lower = -kInfinity, .upper = kInfinity, .value = 9.0, .expected = Status::Zero},
        {.lower = 3.0, .upper = 3.0, .value = 9.0, .expected = Status::Lower},
    };
    const Given statuses{Status::Basic};
    for (std::size_t k = 0; k < cases.size(); ++k)
    {
        SCOPED_TRACE("case " + std::to_string(k));
        const Bounds bounds{.lower = {cases[k].lower}, .upper = {cases[k].upper}, .allowances = {}};
        const std::vector<Real> values{cases[k].value};
        const Basis basis = fitted(bounds, 0, {.statuses = statuses, .values = values});
        EXPECT_EQ(basis.statuses()[0], cases[k].expected);
    }
}

TEST_F(RepairTest, Surplus)
{
    const Given statuses(6, Status::Basic);
    const std::vector<Real> values{0.0, 0.0, 0.0, 0.9, 0.1, 0.8};
    const Basis basis = fitted(boxes(6), 3, {.statuses = statuses, .values = values});
    EXPECT_EQ(held(basis), (std::vector<Index>{0, 1, 2}));
    EXPECT_EQ(basis.statuses()[3], Status::Upper);
    EXPECT_EQ(basis.statuses()[4], Status::Lower);
    EXPECT_EQ(basis.statuses()[5], Status::Upper);
    const Basis blind = fitted(boxes(6), 3, {.statuses = statuses});
    EXPECT_EQ(held(blind), (std::vector<Index>{0, 1, 2}));
    EXPECT_EQ(blind.statuses()[5], Status::Lower);
}

TEST_F(RepairTest, Missing)
{
    const Matrix columns = dependent();
    Factor factor(columns, setting_.tolerances, kThreshold);
    const Given statuses{Status::Basic, Status::Lower, Status::Lower, {}, {}, {}};
    Basis basis = fitted(boxes(6), 3, {.statuses = statuses});
    EXPECT_EQ(held(basis), (std::vector<Index>{0, kVacant, kVacant}));
    const Deficiency deficiency = factor.refactor(basis, setting_.timing);
    const std::vector<Swap> swaps = repair(basis, deficiency, boxes(6), {});
    ASSERT_EQ(swaps.size(), 2U);
    EXPECT_EQ(swaps[0].rejected, kVacant);
    EXPECT_EQ(swaps[1].rejected, kVacant);
    EXPECT_EQ(structurals(basis, columns), 1);
    EXPECT_EQ(std::ranges::count(basis.statuses(), Status::Basic), 3);
    expect_solves(factor.lu(), view_of(columns, basis));
}

TEST_F(RepairTest, Nothing)
{
    const Matrix columns = dependent();
    Factor factor(columns, setting_.tolerances, kThreshold);
    const Given statuses(6);
    Basis basis = fitted(boxes(6), 3, {.statuses = statuses});
    repair(basis, factor.refactor(basis, setting_.timing), boxes(6), {});
    std::vector<Index> header = held(basis);
    std::ranges::sort(header);
    EXPECT_EQ(header, (std::vector<Index>{3, 4, 5}));
    expect_solves(factor.lu(), view_of(columns, basis));
}

TEST_F(RepairTest, Dependent)
{
    const Matrix columns = dependent();
    Factor factor(columns, setting_.tolerances, kThreshold);
    const Given statuses{Status::Basic, Status::Basic, Status::Basic, {}, {}, {}};
    const std::vector<Real> values{0.9, 0.9, 0.9, 0.0, 0.0, 0.0};
    Basis basis = fitted(boxes(6), 3, {.statuses = statuses, .values = values});
    const Deficiency deficiency = factor.refactor(basis, setting_.timing);
    const std::vector<Swap> swaps = repair(basis, deficiency, boxes(6), values);
    ASSERT_EQ(swaps.size(), 1U);
    const Swap swap = swaps.front();
    EXPECT_TRUE(swap.rejected == 0 || swap.rejected == 1);
    EXPECT_TRUE(swap.logical == 3 || swap.logical == 4);
    EXPECT_EQ(basis.header()[to_size(swap.position)], swap.logical);
    EXPECT_EQ(basis.statuses()[to_size(swap.rejected)], Status::Upper);
    EXPECT_EQ(std::ranges::count(basis.statuses(), Status::Basic), 3);
    expect_solves(factor.lu(), view_of(columns, basis));
    EXPECT_TRUE(factor.refactor(basis, setting_.timing).rejected.empty());
}

TEST_F(RepairTest, Random)
{
    Index rejected = 0;
    Index vacant = 0;
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        const Problem problem = random_problem(seed);
        const Outcome outcome = repaired(setting_, problem);
        EXPECT_EQ(std::ranges::count(outcome.statuses, Status::Basic), kSize);
        EXPECT_EQ(std::ranges::count(outcome.header, kVacant), 0);
        for (std::size_t j = 0; j < outcome.statuses.size(); ++j)
        {
            const Bounds &bounds = problem.bounds;
            EXPECT_TRUE(matches(bounds.lower[j], bounds.upper[j], outcome.statuses[j]));
        }
        for (const Swap &swap : outcome.swaps)
        {
            EXPECT_EQ(outcome.header[to_size(swap.position)], swap.logical);
            vacant += swap.rejected == kVacant ? 1 : 0;
            rejected += swap.rejected == kVacant ? 0 : 1;
        }
    }
    EXPECT_GT(rejected, 0);
    EXPECT_GT(vacant, 0);
}

TEST_F(RepairTest, Repeatable)
{
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        const Outcome first = repaired(setting_, random_problem(seed));
        const Outcome second = repaired(setting_, random_problem(seed));
        EXPECT_EQ(first.statuses, second.statuses);
        EXPECT_EQ(first.header, second.header);
    }
}

TEST_F(RepairTest, Rounds)
{
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        const Problem problem = random_problem(seed);
        const Bounds &bounds = problem.bounds;
        Basis basis = fitted(bounds, kSize, {.statuses = problem.statuses});
        Index left = kSize + 1;
        for (const Real u : {0.01, kThreshold, 0.5, 1.0})
        {
            Factor factor(problem.columns, setting_.tolerances, u);
            const std::vector<Swap> swaps =
                repair(basis, factor.refactor(basis, setting_.timing), bounds, {});
            const Index now = structurals(basis, problem.columns);
            EXPECT_TRUE(swaps.empty() || now < left);
            left = now;
        }
    }
}

TEST_F(RepairTest, Sizes)
{
    const Given statuses(6);
    const std::vector<Real> values(5, 0.0);
    failure([&] { fitted(boxes(5), 3, {.statuses = statuses}); }, ErrorKind::Internal);
    failure([&] { fitted(boxes(6), 3, {.statuses = statuses, .values = values}); },
            ErrorKind::Internal);
    failure([&] { fitted(boxes(6), 7, {.statuses = statuses}); }, ErrorKind::Internal);
    Basis basis = fitted(boxes(6), 3, {.statuses = statuses});
    failure([&] { repair(basis, {}, boxes(5), {}); }, ErrorKind::Internal);
    failure([&] { repair(basis, {}, boxes(6), values); }, ErrorKind::Internal);
}

TEST_F(RepairTest, Empty)
{
    const Basis basis = fitted(boxes(0), 0, {.statuses = {}});
    EXPECT_TRUE(basis.header().empty());
    const Given statuses{Status::Basic, std::nullopt};
    const Basis free = fitted(boxes(2), 0, {.statuses = statuses});
    EXPECT_EQ(statuses_of(free), (std::vector<Status>{Status::Lower, Status::Lower}));
}
