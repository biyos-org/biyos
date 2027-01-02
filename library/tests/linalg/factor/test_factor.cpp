#include "linalg/factor/factor.hpp"

#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"
#include "solutions.hpp"
#include "solvers.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::to_size;
using biyos::linalg::Block;
using biyos::linalg::Inertia;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Part;
using biyos::linalg::Report;
using biyos::test::assemble;
using biyos::test::badly_scaled;
using biyos::test::bits_of;
using biyos::test::column_of;
using biyos::test::dependent;
using biyos::test::failure;
using biyos::test::indefinite;
using biyos::test::kMild;
using biyos::test::kSides;
using biyos::test::kSizes;
using biyos::test::quasidefinite;
using biyos::test::refusal;
using biyos::test::sides;
using biyos::test::singular;
using biyos::test::Sizes;
using biyos::test::SolverTest;
using biyos::test::System;
using biyos::test::weak;

constexpr Sizes kSquare{.primal = 8, .dual = 8, .links = 2};
constexpr Sizes kWide{.primal = 40, .dual = 30, .links = 3};
constexpr Sizes kWeak[] = {
    {.primal = 150, .dual = 60, .links = 8},
    {.primal = 150, .dual = 30, .links = 20},
};
constexpr std::uint64_t kSeeds = 4;
constexpr std::uint64_t kDraws = 12;
constexpr Index kCopies = 4;
constexpr Real kSteep = 1e-300;
constexpr Real kFlat = 1e10;

std::vector<System> family(std::uint64_t seed)
{
    const System system = indefinite(seed, kSizes);
    const System square = quasidefinite(seed, kSquare);
    return {system,
            badly_scaled(system, seed, kMild),
            square,
            badly_scaled(square, seed, kMild),
            indefinite(seed, kSquare),
            quasidefinite(seed, kWide)};
}

std::vector<Part> parts_of(const LinearSolver &solver)
{
    if (!solver.capabilities().partial)
    {
        return {Part::All};
    }
    return {Part::All, Part::Lower, Part::Diagonal, Part::Upper, Part::DiagonalUpper};
}

Matrix filled(const Block &dense)
{
    std::vector<biyos::test::Entry> entries;
    for (Index j = 0; j < dense.columns(); ++j)
    {
        for (Index i = j; i < dense.rows(); ++i)
        {
            entries.push_back({i, j, dense.at(i, j)});
        }
    }
    return assemble(dense.rows(), entries);
}

Matrix diagonal(std::vector<Real> values)
{
    std::vector<biyos::test::Entry> entries;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        const auto k = static_cast<Index>(i);
        entries.push_back({.row = k, .column = k, .value = values[i]});
    }
    return assemble(static_cast<Index>(values.size()), std::move(entries));
}

Matrix zero_column()
{
    return assemble(5,
                    {{0, 0, 0.0},
                     {1, 0, 2.0},
                     {3, 0, 1.0},
                     {1, 1, -1.0},
                     {4, 1, 3.0},
                     {2, 2, 0.0},
                     {3, 3, 0.0},
                     {4, 3, 1.0},
                     {4, 4, 2.0}});
}

Matrix duplicated()
{
    return assemble(4,
                    {{0, 0, 7e-7},
                     {1, 0, 0.3},
                     {2, 0, -0.3},
                     {3, 0, -0.3},
                     {1, 1, 0.6},
                     {2, 1, 0.8},
                     {3, 1, 0.8},
                     {2, 2, 0.0},
                     {3, 2, 0.0},
                     {3, 3, 0.0}});
}

Matrix steep(Real left, Real right)
{
    return assemble(3,
                    {{0, 0, 0.0},
                     {1, 0, left / kSteep},
                     {2, 0, right / kSteep},
                     {1, 1, left * left / kFlat},
                     {2, 1, left * right / kFlat},
                     {2, 2, right * right / kFlat}});
}

}

namespace biyos::test
{

std::vector<Solver> solvers_in(Build build)
{
    std::vector<Solver> solvers;
    for (const std::string &name : build()->registry().names<linalg::LinearSolver>())
    {
        solvers.push_back({.name = name, .build = build});
    }
    return solvers;
}

std::string solver_name(const testing::TestParamInfo<Solver> &info)
{
    return info.param.name;
}

void PrintTo(const Solver &solver, std::ostream *out)
{
    *out << solver.name;
}

std::unique_ptr<linalg::LinearSolver> SolverTest::made() const
{
    return env_->registry().make<linalg::LinearSolver>(GetParam().name, Lookup(env_->options()));
}

void SolverTest::expect_close(const linalg::Block &a, const linalg::Block &b) const
{
    test::expect_close(tolerances_, a, b);
}

void SolverTest::expect_solves(linalg::LinearSolver &solver, const linalg::Matrix &a)
{
    const Block b = sides(a.pattern().size(), kSides);
    expect_close(applied(a, solved(solver, Part::All, b)), b);
}

std::int64_t SolverTest::timed(std::string_view name) const
{
    std::int64_t count = 0;
    for (const TimingTree::Node &node : tree_.nodes())
    {
        const bool nested =
            node.parent != TimingTree::kNone && tree_.nodes()[node.parent].name == node.name;
        count += node.name == name && !nested ? node.count : 0;
    }
    return count;
}

}

TEST_P(SolverTest, Families)
{
    const auto solver = made();
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        for (const System &system : family(seed))
        {
            const Report &report = factored(*solver, system.matrix);
            EXPECT_EQ(report.claim, Report::Claim::Exact);
            EXPECT_EQ(report.inertia, system.inertia);
            EXPECT_EQ(report.rank, system.inertia.rank());
            EXPECT_TRUE(report.zeros.empty());
            EXPECT_EQ(report.perturbed, 0);
            expect_solves(*solver, system.matrix);
        }
    }
}

TEST_P(SolverTest, Weak)
{
    const auto solver = made();
    for (const Sizes &sizes : kWeak)
    {
        for (std::uint64_t seed = 1; seed <= kDraws; ++seed)
        {
            const System system = weak(seed, sizes);
            const Report &report = factored(*solver, system.matrix);
            EXPECT_EQ(report.claim, Report::Claim::Exact);
            EXPECT_EQ(report.inertia, system.inertia) << seed;
        }
    }
}

TEST_P(SolverTest, Single)
{
    const auto solver = made();
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        for (const System &system : family(seed))
        {
            const Report &report = factored(*solver, filled(system.dense));
            EXPECT_LE(report.statistics.supernodes, 1);
            EXPECT_EQ(report.delayed, 0);
            EXPECT_EQ(report.inertia, system.inertia);
        }
    }
}

TEST_P(SolverTest, Parts)
{
    const auto solver = made();
    if (!solver->capabilities().partial)
    {
        return;
    }
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        for (const System &system : family(seed))
        {
            factored(*solver, system.matrix);
            const Block b = sides(system.matrix.pattern().size(), kSides);
            const Block whole = solved(*solver, Part::All, b);
            const Block lower = solved(*solver, Part::Lower, b);
            const Block upper =
                solved(*solver, Part::Upper, solved(*solver, Part::Diagonal, lower));
            expect_close(upper, whole);
            expect_close(solved(*solver, Part::DiagonalUpper, lower), whole);
        }
    }
}

TEST_P(SolverTest, Columns)
{
    const auto solver = made();
    for (const System &system : family(1))
    {
        factored(*solver, system.matrix);
        const Block b = sides(system.matrix.pattern().size(), kSides);
        for (const Part part : parts_of(*solver))
        {
            const Block whole = solved(*solver, part, b);
            for (Index j = 0; j < kSides; ++j)
            {
                expect_close(solved(*solver, part, column_of(b, j)), column_of(whole, j));
            }
        }
    }
}

TEST_P(SolverTest, Singular)
{
    const auto solver = made();
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = singular(seed, kSizes, kCopies);
        const Index n = system.matrix.pattern().size();
        const Report &report = factored(*solver, system.matrix);
        const Inertia &found = report.inertia;
        EXPECT_EQ(found.positive + found.negative + found.zero, n);
        EXPECT_GE(found.positive, system.inertia.positive);
        EXPECT_GE(found.negative, system.inertia.negative);
        EXPECT_EQ(report.rank, n - found.zero);
        EXPECT_EQ(report.zeros.size(), to_size(found.zero));
        EXPECT_TRUE(std::ranges::is_sorted(report.zeros));
        EXPECT_EQ(std::ranges::adjacent_find(report.zeros), report.zeros.end());
        const Block b = sides(n, 1);
        if (solver->capabilities().partial)
        {
            EXPECT_EQ(solved(*solver, Part::Lower, b).columns(), 1);
            EXPECT_EQ(solved(*solver, Part::Upper, b).columns(), 1);
        }
    }
}

TEST_P(SolverTest, Zeros)
{
    const auto solver = made();
    const Report &report = factored(*solver, zero_column());
    EXPECT_EQ(report.zeros, (std::vector<Index>{2}));
    EXPECT_EQ(report.inertia, (Inertia{.positive = 2, .negative = 2, .zero = 1}));
    const Block b = sides(5, 1);
    EXPECT_EQ(refusal([&] { solved(*solver, Part::All, b); }),
              "invalid argument: solve: factor has 1 zero pivots");
    EXPECT_EQ(factored(*solver, diagonal({1.0, 0.0, -2.0, 0.0})).zeros, (std::vector<Index>{1, 3}));
    const Matrix coupled = assemble(3, {{0, 0, 0.5}, {2, 0, 1.0}, {1, 1, 0.0}, {2, 2, 0.5}});
    EXPECT_EQ(factored(*solver, coupled).zeros, (std::vector<Index>{1}));
    EXPECT_EQ(report.inertia, (Inertia{.positive = 1, .negative = 1, .zero = 1}));
    const Matrix swapped =
        assemble(4, {{0, 0, 0.0}, {3, 0, 1.0}, {1, 1, 0.0}, {2, 2, 0.0}, {3, 3, 0.0}});
    EXPECT_EQ(factored(*solver, swapped).zeros, (std::vector<Index>{1, 2}));
    EXPECT_EQ(report.inertia, (Inertia{.positive = 1, .negative = 1, .zero = 2}));
}

TEST_P(SolverTest, Dependent)
{
    const auto solver = made();
    const System system = dependent();
    const Report &report = factored(*solver, system.matrix);
    EXPECT_EQ(report.inertia, system.inertia);
    EXPECT_EQ(report.rank, 4);
    EXPECT_EQ(report.zeros.size(), 1U);
}

TEST_P(SolverTest, Duplicate)
{
    const auto solver = made();
    const Report &report = factored(*solver, duplicated());
    EXPECT_EQ(report.zeros.size(), 1U);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 2, .negative = 1, .zero = 1}));
}

TEST_P(SolverTest, Steep)
{
    const auto solver = made();
    const std::vector<Real> scale{kSteep, kFlat, kFlat};
    const Report &report = factored(*solver, steep(0.3, 0.7), {.scale = scale});
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 1, .negative = 1, .zero = 1}));
}

TEST_P(SolverTest, Refactor)
{
    const auto solver = made();
    const System system = indefinite(1, kSizes);
    const System scaled = badly_scaled(system, 1, kMild);
    const System other = indefinite(2, kSizes);
    ASSERT_EQ(scaled.matrix.pattern().starts().size(), system.matrix.pattern().starts().size());
    const Report &report = factored(*solver, system.matrix);
    const auto statistics = report.statistics;
    for (const System *next : {&scaled, &system, &scaled})
    {
        EXPECT_EQ(refactored(*solver, next->matrix).inertia, next->inertia);
        expect_solves(*solver, next->matrix);
        EXPECT_EQ(report.statistics.entries, statistics.entries);
        EXPECT_EQ(report.statistics.flops, statistics.flops);
    }
    EXPECT_EQ(timed("analyse"), 1);
    EXPECT_EQ(timed("factor"), 4);
    EXPECT_EQ(refusal([&] { refactored(*solver, other.matrix); }),
              "invalid argument: values: " + std::to_string(other.matrix.values().size()) +
                  " for " + std::to_string(system.matrix.values().size()) + " entries");
}

TEST_P(SolverTest, Repeats)
{
    const auto solver = made();
    if (!solver->capabilities().repeatable)
    {
        return;
    }
    const System system = indefinite(3, kSizes);
    const Block b = sides(system.matrix.pattern().size(), kSides);
    factored(*solver, system.matrix);
    const Block first = solved(*solver, Part::All, b);
    refactored(*solver, system.matrix);
    EXPECT_EQ(bits_of(solved(*solver, Part::All, b)), bits_of(first));
    const auto other = made();
    factored(*other, system.matrix);
    EXPECT_EQ(bits_of(solved(*other, Part::All, b)), bits_of(first));
}

TEST_P(SolverTest, Refused)
{
    const auto solver = made();
    factored(*solver, diagonal({1.0, 2.0}));
    if (solver->capabilities().sparse_side)
    {
        return;
    }
    const std::vector<Index> rows{0};
    std::vector<Real> solution(1);
    EXPECT_EQ(failure([&] { solved_sparse(*solver, rows, solution); }, ErrorKind::Unsupported),
              "unsupported: solve: sparse right side needs sparse_side");
}

TEST_P(SolverTest, Whole)
{
    const auto solver = made();
    factored(*solver, diagonal({1.0, 2.0}));
    if (solver->capabilities().partial)
    {
        return;
    }
    const Block b = sides(2, 1);
    EXPECT_EQ(failure([&] { solved(*solver, Part::Lower, b); }, ErrorKind::Unsupported),
              "unsupported: solve: partial solve needs partial");
}

TEST_P(SolverTest, Empty)
{
    const auto solver = made();
    const Report &report = factored(*solver, diagonal({}));
    EXPECT_EQ(report.inertia, (Inertia{.positive = 0, .negative = 0, .zero = 0}));
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(solved(*solver, Part::All, Block(0, 3)).columns(), 3);
}
