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

#include <cstddef>
#include <new>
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
using biyos::test::Basis;
using biyos::test::Engine;
using biyos::test::random_basis;

constexpr Real kThreshold = 0.1;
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

}

TEST(AllocationTest, Lu)
{
    Env env;
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    Engine engine(1);
    const Basis small = random_basis(engine, {.size = kSmall, .extras = 0, .spread = 0});
    const Basis large = random_basis(engine, {.size = kLarge, .extras = kExtras, .spread = 0});
    Lu lu(Tolerances(Lookup(env.options())));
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
