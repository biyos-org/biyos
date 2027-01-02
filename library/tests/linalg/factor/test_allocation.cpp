#include "linalg/factor/factor.hpp"

#include "allocations.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "star.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_offset;
using biyos::to_size;
using biyos::linalg::Block;
using biyos::linalg::Hints;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Part;
using biyos::linalg::Pattern;
using biyos::linalg::Report;
using biyos::linalg::Target;
using biyos::test::allocated_bytes;
using biyos::test::allocations;
using biyos::test::assemble;
using biyos::test::Entry;
using biyos::test::exhausted;
using biyos::test::failures;
using biyos::test::indefinite;
using biyos::test::kSizes;
using biyos::test::linalg_env;
using biyos::test::Star;
using biyos::test::stars;

constexpr std::size_t kAttempts = 5000;
constexpr std::size_t kNodes = 16;
constexpr Index kLeaves = 600;
constexpr Index kMany = 7000;
constexpr Index kHub = 40;
constexpr Index kWide = 3;
constexpr Index kSquare = 60;

Matrix indefinite_matrix()
{
    return indefinite(1, kSizes).matrix;
}

Matrix hub(Index leaves)
{
    const Index size = leaves + kHub;
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    std::vector<Real> values;
    for (Index j = 0; j < size; ++j)
    {
        rows.push_back(j);
        values.push_back(size);
        for (Index i = (std::max)(j + 1, leaves); i < size; ++i)
        {
            rows.push_back(i);
            values.push_back(1.0);
        }
        starts.push_back(to_offset(rows.size()));
    }
    return {Pattern(size, std::move(starts), std::move(rows)), std::move(values)};
}

Matrix delayed(Index leaves)
{
    std::vector<Entry> entries;
    for (Index j = leaves; j < 2 * leaves; ++j)
    {
        entries.push_back({j - leaves, j - leaves, 0.0});
        entries.push_back({j, j - leaves, 1.0});
        entries.push_back({j, j, Real(leaves)});
        for (Index i = j + 1; i < 2 * leaves; ++i)
        {
            entries.push_back({i, j, 1.0});
        }
    }
    return assemble(2 * leaves, std::move(entries));
}

std::size_t solve_allocations(LinearSolver &solver, Index size, Index columns, Timing timing)
{
    Block side(size, columns);
    const std::size_t first = allocations();
    solver.solve(Part::All, side, timing);
    return allocations() - first;
}

Block solved(LinearSolver &solver, Index size, Index columns, Timing timing)
{
    Block x(size, columns);
    std::ranges::fill(x.values(), 1.0);
    solver.solve(Part::All, x, timing);
    return x;
}

struct Trial
{
    bool failed;
    Index delayed;
    Block x;
};

Trial factored(const Matrix &a, std::size_t successes)
{
    const auto env = linalg_env();
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    const auto solver = env->registry().make<LinearSolver>("multifrontal", Lookup(env->options()));
    solver->analyse(a.pattern(), {}, timing);
    const bool failed = exhausted(successes, [&] { solver->factor(a.values(), timing); });
    const Index delayed = solver->factor(a.values(), timing).delayed;
    EXPECT_GT(delayed, 0);
    return {.failed = failed,
            .delayed = delayed,
            .x = solved(*solver, a.pattern().size(), 1, timing)};
}

Trial widened(const Matrix &a, std::size_t successes)
{
    const auto env = linalg_env();
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    const Index size = a.pattern().size();
    const auto solver = env->registry().make<LinearSolver>("multifrontal", Lookup(env->options()));
    solver->analyse(a.pattern(), {.refined = true}, timing);
    solver->aim(Target::Other);
    const Index delayed = solver->factor(a.values(), timing).delayed;
    const bool failed = exhausted(successes, [&] { solved(*solver, size, kWide, timing); });
    return {.failed = failed, .delayed = delayed, .x = solved(*solver, size, kWide, timing)};
}

void expect_retried(const Matrix &a, Trial (*tried)(const Matrix &, std::size_t))
{
    const Trial calm = tried(a, kAttempts);
    ASSERT_FALSE(calm.failed);
    std::size_t successes = 0;
    Trial trial = tried(a, successes);
    while (trial.failed && successes < kAttempts)
    {
        EXPECT_EQ(trial.delayed, calm.delayed);
        EXPECT_TRUE(std::ranges::equal(trial.x.values(), calm.x.values(), identical)) << successes;
        trial = tried(a, ++successes);
    }
    EXPECT_GT(successes, 0U);
    EXPECT_LT(successes, kAttempts);
}

void expect_quiet(const Matrix &a, const Hints &hints)
{
    const auto env = linalg_env();
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    const Lookup lookup(env->options());
    for (const std::string &name : env->registry().names<LinearSolver>())
    {
        SCOPED_TRACE(name);
        const auto warm = env->registry().make<LinearSolver>(name, lookup);
        warm->analyse(a.pattern(), hints, timing);
        warm->factor(a.values(), timing);
        const auto solver = env->registry().make<LinearSolver>(name, lookup);
        solver->analyse(a.pattern(), hints, timing);
        const std::size_t first = allocations();
        solver->factor(a.values(), timing);
        solver->factor(a.values(), timing);
        EXPECT_EQ(allocations(), first);
    }
}

void expect_thrown(const Matrix &a, const std::string &name)
{
    const auto env = linalg_env();
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    const Lookup lookup(env->options());
    const auto run = [&]
    {
        const auto solver = env->registry().make<LinearSolver>(name, lookup);
        solver->analyse(a.pattern(), {}, timing);
        solver->factor(a.values(), timing);
    };
    run();
    const std::size_t found = failures(kAttempts, run);
    EXPECT_GT(found, 0U);
    EXPECT_LT(found, kAttempts);
}

}

TEST(AllocationTest, Factor)
{
    expect_quiet(indefinite_matrix(), {});
}

TEST(AllocationTest, Refined)
{
    const auto env = linalg_env();
    TimingTree tree;
    tree.reserve(kNodes);
    const Timing timing{env->stream(), tree};
    const Star dear{.leaves = kLeaves, .border = 1, .pivot = 1e-5, .corner = 1.0};
    const Star calm{.leaves = kLeaves, .border = 1, .pivot = 1.0, .corner = 1.0};
    const Star poor{.leaves = 2, .border = 2, .pivot = 3e-8, .corner = 2.3e-8};
    const Star twins{.leaves = 2, .border = 2, .pivot = 3e-8, .corner = 0.0};
    const Matrix a = stars(std::vector<Star>{dear, poor});
    const Matrix singular = stars(std::vector<Star>{dear, twins});
    const auto solver = env->registry().make<LinearSolver>("multifrontal", Lookup(env->options()));
    solver->analyse(a.pattern(), {.refined = true}, timing);
    EXPECT_EQ(solver->factor(stars(std::vector<Star>{calm, twins}).values(), timing).zeros.size(),
              1U);
    solver->factor(a.values(), timing);
    const std::size_t first = allocations();
    solver->factor(a.values(), timing);
    solver->factor(singular.values(), timing);
    EXPECT_EQ(allocations(), first);
    EXPECT_EQ(solver->factor(singular.values(), timing).claim, Report::Claim::Perturbed);
}

TEST(AllocationTest, Failed)
{
    const Matrix a = indefinite_matrix();
    for (const std::string &name : linalg_env()->registry().names<LinearSolver>())
    {
        SCOPED_TRACE(name);
        expect_thrown(a, name);
    }
}

TEST(AllocationTest, Hinted)
{
    const Matrix a = indefinite_matrix();
    const std::vector<Real> scale(to_size(a.pattern().size()), 2.0);
    expect_quiet(a, {.scale = scale});
}

TEST(AllocationTest, Width)
{
    const auto env = linalg_env();
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    const Matrix a = hub(kLeaves);
    const Index size = a.pattern().size();
    const auto solver = env->registry().make<LinearSolver>("multifrontal", Lookup(env->options()));
    const std::size_t first = allocated_bytes();
    solver->analyse(a.pattern(), {}, timing);
    const std::size_t waiting = to_size(kLeaves) * to_size(kHub) * sizeof(Real);
    EXPECT_LT(allocated_bytes() - first, waiting * to_size(LinearSolver::kPanel));
    solver->factor(a.values(), timing);
    solve_allocations(*solver, size, 1, timing);
    EXPECT_EQ(solve_allocations(*solver, size, 1, timing), 0U);
    EXPECT_GT(solve_allocations(*solver, size, kWide, timing), 0U);
    EXPECT_EQ(solve_allocations(*solver, size, kWide, timing), 0U);
    EXPECT_EQ(solve_allocations(*solver, size, kWide - 1, timing), 0U);
    solver->factor(a.values(), timing);
    EXPECT_EQ(solve_allocations(*solver, size, kWide, timing), 0U);
}

TEST(AllocationTest, Retried)
{
    expect_retried(delayed(kSquare), factored);
}

TEST(AllocationTest, Widened)
{
    expect_retried(hub(kMany), widened);
}

TEST(AllocationTest, Corrected)
{
    const Star weak{.leaves = 400, .border = 20, .pivot = 4e-5, .corner = 1e-3};
    expect_retried(stars(std::vector<Star>{weak}), widened);
}
