#include "allocations.hpp"
#include "bases.hpp"
#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "draws.hpp"
#include "setting.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::to_size;
using biyos::basis::Status;
using biyos::simplex::Basis;
using biyos::simplex::Exchange;
using biyos::simplex::Factor;
using biyos::simplex::Matrix;
using biyos::simplex::Next;
using biyos::test::allocations;
using biyos::test::dense_column;
using biyos::test::Engine;
using biyos::test::kThreshold;
using biyos::test::largest;
using biyos::test::random_matrix;
using biyos::test::Setting;
using biyos::test::slack_basis;

constexpr Index kSize = 200;
constexpr Index kExtras = 6;

struct Counted
{
    std::size_t kept = 0;
    std::size_t refactored = 0;
};

}

TEST(AllocationTest, Exchange)
{
    Setting setting;
    Engine engine(3);
    const Matrix columns = random_matrix(engine, kSize, kExtras);
    Basis basis = slack_basis(columns);
    Factor factor(columns, setting.tolerances, kThreshold);
    EXPECT_TRUE(factor.refactor(basis, setting.timing).rejected.empty());
    Counted counted;
    std::vector<Real> x(to_size(kSize));
    std::vector<Real> y(to_size(kSize));
    for (Index j = 0; j < kSize; ++j)
    {
        const std::vector<Real> column = dense_column(columns, j);
        const std::size_t first = allocations();
        std::ranges::copy(column, x.begin());
        std::ranges::copy(column, y.begin());
        EXPECT_EQ(factor.solve(x), Next::Continue);
        EXPECT_EQ(factor.solve_transposed(y), Next::Continue);
        const Index position = largest(x);
        const Exchange exchange{.position = position, .entering = j, .leaving = Status::Lower};
        const Next next = factor.replace(exchange, x[to_size(position)]);
        basis.exchange(exchange);
        EXPECT_EQ(allocations(), first);
        if (next == Next::Refactor)
        {
            ++counted.refactored;
            EXPECT_TRUE(factor.refactor(basis, setting.timing).rejected.empty());
        }
        else
        {
            ++counted.kept;
        }
    }
    EXPECT_GT(counted.kept, 0U);
    EXPECT_GT(counted.refactored, 0U);
}
