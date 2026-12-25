#include "allocations.hpp"
#include "basis.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "draws.hpp"
#include "linalg/lu/lu.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <new>
#include <numeric>
#include <span>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Error;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Lu;
using biyos::linalg::lu::Column;
using biyos::linalg::lu::Update;
using biyos::test::allocations;
using biyos::test::Basis;
using biyos::test::Engine;
using biyos::test::random_basis;

constexpr Real kThreshold = 0.1;
constexpr Real kStore = 1.0;
constexpr Index kSmall = 20;
constexpr Index kLarge = 200;
constexpr Index kExtras = 6;

bool failed(Lu &lu, const Basis &basis, const Timing &timing, std::size_t successes)
{
    try
    {
        const biyos::test::PendingFailure failure(successes);
        lu.factor(basis.source(), basis.chosen, kThreshold, timing);
    }
    catch (const std::bad_alloc &)
    {
        return true;
    }
    return false;
}

void expect_refused(Lu &lu, Index size)
{
    std::vector<Real> x(to_size(size), 1.0);
    EXPECT_THROW(lu.solve(x), Error);
    EXPECT_THROW(lu.solve_transposed(x), Error);
    EXPECT_THROW(lu.factors(), Error);
    EXPECT_THROW(lu.complete(), Error);
}

Index largest(std::span<const Real> y)
{
    Index result = 0;
    for (std::size_t i = 0; i < y.size(); ++i)
    {
        result = std::abs(y[i]) > std::abs(y[to_size(result)]) ? biyos::to_index(i) : result;
    }
    return result;
}

}

TEST(AllocationTest, Lu)
{
    Env env;
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Engine engine(1);
    const Basis small = random_basis(engine, {.size = kSmall, .extras = 0, .spread = 0});
    const Basis large = random_basis(engine, {.size = kLarge, .extras = kExtras, .spread = 0});
    Lu lu(Tolerances(Lookup(env.options())), kStore);
    std::size_t successes = 0;
    lu.factor(small.source(), small.chosen, kThreshold, timing);
    while (failed(lu, large, timing, successes))
    {
        expect_refused(lu, kSmall);
        expect_refused(lu, kLarge);
        lu.factor(small.source(), small.chosen, kThreshold, timing);
        ++successes;
    }
    EXPECT_GT(successes, 0U);
    std::vector<Real> x(to_size(kLarge), 1.0);
    lu.solve(x);
}

TEST(AllocationTest, Replace)
{
    Env env;
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Engine engine(2);
    const Basis basis = random_basis(engine, {.size = kLarge, .extras = kExtras, .spread = 0});
    Lu lu(Tolerances(Lookup(env.options())), kStore);
    lu.factor(basis.source(), basis.chosen, kThreshold, timing);
    std::vector<Index> rows(to_size(kLarge));
    std::iota(rows.begin(), rows.end(), 0);
    const std::vector<Real> one{1.0};
    std::vector<Real> x(to_size(kLarge), 1.0);
    std::vector<Real> y(to_size(kLarge), 0.0);
    std::size_t refused = 0;
    std::size_t stale = 0;
    std::size_t done = 0;
    const std::size_t first = allocations();
    for (Index position = 0; position < kLarge; ++position)
    {
        std::ranges::fill(y, 0.0);
        y[to_size(position)] = 1.0;
        lu.solve_transposed(y);
        const Index row = largest(y);
        const Column column{.rows = std::span(rows).subspan(to_size(row), 1), .values = one};
        refused += lu.replace(position, column, 2.0 * y[to_size(row)]) == Update::Unstable;
        const Update update = lu.replace(position, column, y[to_size(row)]);
        done += update == Update::Done;
        stale += update == Update::Stale;
        lu.solve(x);
        lu.solve_transposed(x);
    }
    EXPECT_EQ(allocations(), first);
    EXPECT_GT(done, 0U);
    EXPECT_GT(refused, 0U);
    EXPECT_GT(stale, 0U);
}
