#include "linalg/factor/factor.hpp"

#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Block;
using biyos::linalg::Inertia;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Part;
using biyos::linalg::Report;
using biyos::test::assemble;
using biyos::test::badly_scaled;
using biyos::test::brick_name;
using biyos::test::Contract;
using biyos::test::failure;
using biyos::test::indefinite;
using biyos::test::kMild;
using biyos::test::linalg_env;
using biyos::test::quasidefinite;
using biyos::test::refusal;
using biyos::test::registered;
using biyos::test::singular;
using biyos::test::Sizes;
using biyos::test::System;

constexpr Sizes kSizes{.primal = 30, .dual = 12, .links = 3};
constexpr Sizes kSquare{.primal = 8, .dual = 8, .links = 2};
constexpr Sizes kWide{.primal = 40, .dual = 30, .links = 3};
constexpr std::uint64_t kSeeds = 4;
constexpr Index kCopies = 4;
constexpr Index kSides = LinearSolver::kPanel + 3;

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

Block sides(Index n, Index count)
{
    Block b(n, count);
    for (Index j = 0; j < count; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            b.at(i, j) = 1.0 + static_cast<Real>((i * 5 + j * 3) % 7) / 2.0;
        }
    }
    return b;
}

Block applied(const Matrix &a, const Block &x)
{
    const std::span<const Offset> starts = a.pattern().starts();
    const std::span<const Index> rows = a.pattern().rows();
    Block y(x.rows(), x.columns());
    for (Index c = 0; c < x.columns(); ++c)
    {
        for (Index j = 0; j < a.pattern().size(); ++j)
        {
            for (Offset p = starts[to_size(j)]; p < starts[to_size(j) + 1]; ++p)
            {
                const Index i = rows[to_size(p)];
                const Real value = a.values()[to_size(p)];
                y.at(i, c) += value * x.at(j, c);
                y.at(j, c) += i == j ? 0.0 : value * x.at(i, c);
            }
        }
    }
    return y;
}

std::vector<std::uint64_t> bits_of(const Block &block)
{
    std::vector<std::uint64_t> bits;
    for (const Real value : block.values())
    {
        bits.push_back(std::bit_cast<std::uint64_t>(value));
    }
    return bits;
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

class SolverTest : public Contract<LinearSolver, linalg_env>
{
  protected:
    const Report &factored(LinearSolver &solver, const Matrix &a)
    {
        solver.analyse(a.pattern(), {}, timing_);
        return solver.factor(a.values(), timing_);
    }

    const Report &refactored(LinearSolver &solver, const Matrix &a)
    {
        return solver.factor(a.values(), timing_);
    }

    Block solved(LinearSolver &solver, Part part, Block b)
    {
        solver.solve(part, b, timing_);
        return b;
    }

    void solved_sparse(LinearSolver &solver, std::span<const Index> rows, std::span<Real> solution)
    {
        const std::vector<Real> values(rows.size(), 1.0);
        solver.solve_sparse({rows, values}, rows, solution, timing_);
    }

    void expect_close(const Block &a, const Block &b) const;
    void expect_solves(LinearSolver &solver, const Matrix &a);
    std::int64_t timed(std::string_view name) const;

  private:
    TimingTree tree_;
    Timing timing_{env_->stream(), tree_};
    Tolerances tolerances_{Lookup(env_->options())};
};

void SolverTest::expect_close(const Block &a, const Block &b) const
{
    ASSERT_EQ(a.rows(), b.rows());
    ASSERT_EQ(a.columns(), b.columns());
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            EXPECT_TRUE(tolerances_.approx_equal(a.at(i, j), b.at(i, j)))
                << i << " " << j << " " << a.at(i, j) << " " << b.at(i, j);
        }
    }
}

void SolverTest::expect_solves(LinearSolver &solver, const Matrix &a)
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
            EXPECT_EQ(report.delayed, 0);
            expect_solves(*solver, system.matrix);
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

INSTANTIATE_TEST_SUITE_P(Bricks,
                         SolverTest,
                         testing::ValuesIn(registered<LinearSolver, linalg_env>()),
                         brick_name);
