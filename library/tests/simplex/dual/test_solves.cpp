#include "bases.hpp"
#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "programs.hpp"
#include "ready.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/dual/solves.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::to_size;
using biyos::basis::Status;
using biyos::simplex::Basis;
using biyos::simplex::Matrix;
using biyos::simplex::Next;
using biyos::simplex::dual::Solves;
using biyos::test::basis_with;
using biyos::test::dense_column;
using biyos::test::exactly;
using biyos::test::kPositive;
using biyos::test::Program;
using biyos::test::Ready;

using Reals = std::vector<Real>;

constexpr Real kExact = 1e-13;

const Program kSquare{
    .variables = {{.cost = 0.0, .range = {.lower = -1.0, .upper = 2.0}, .column = {{0, 2.0}}},
                  {.cost = 0.0, .range = kPositive, .column = {{0, 1.0}, {1, -3.0}, {2, 1.0}}},
                  {.cost = 0.0, .range = kPositive, .column = {{1, 1.0}, {2, 4.0}}},
                  {.cost = 0.0, .range = {.lower = 0.0, .upper = 5.0}, .column = {{2, -1.0}}}},
    .rows = {{.range = exactly(1.0)},
             {.range = {.lower = 0.0, .upper = 1.0}},
             {.range = kPositive}},
};

const std::vector<Index> kNonbasic{0, 3, 4, 6};

Ready square()
{
    return Ready(kSquare, basis_with(3, 7, {1, 5, 2}));
}

Real product(std::span<const Real> x, std::span<const Real> y)
{
    Real sum = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        sum += x[i] * y[i];
    }
    return sum;
}

Reals combined(const Matrix &columns, const Basis &basis, std::span<const Real> weights)
{
    Reals sum(weights.size(), 0.0);
    for (std::size_t i = 0; i < weights.size(); ++i)
    {
        const Reals column = dense_column(columns, basis.header()[i]);
        for (std::size_t k = 0; k < sum.size(); ++k)
        {
            sum[k] += weights[i] * column[k];
        }
    }
    return sum;
}

void expect_near(std::span<const Real> values, std::span<const Real> expected)
{
    ASSERT_EQ(values.size(), expected.size());
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        EXPECT_NEAR(values[i], expected[i], kExact) << i;
    }
}

}

TEST(SolveTest, Row)
{
    Ready ready = square();
    const Matrix &columns = ready.form.columns;
    const std::span<const Index> header = ready.run.basis.header();
    Solves solves(ready.form);
    ASSERT_EQ(solves.row(ready.run.factor, 2), Next::Continue);
    solves.combine(header, -1.0);
    for (std::size_t i = 0; i < header.size(); ++i)
    {
        const Real value = product(solves.rho(), dense_column(columns, header[i]));
        EXPECT_NEAR(value, i == 2 ? 1.0 : 0.0, kExact);
        EXPECT_EQ(solves.row()[to_size(header[i])], 0.0);
    }
    for (const Index j : kNonbasic)
    {
        const Real value = product(solves.rho(), dense_column(columns, j));
        EXPECT_NE(value, 0.0);
        EXPECT_NEAR(solves.row()[to_size(j)], value, kExact);
        EXPECT_EQ(solves.direction()[to_size(j)], solves.row()[to_size(j)]);
    }
    solves.combine(header, 1.0);
    EXPECT_EQ(solves.direction()[0], -solves.row()[0]);
}

TEST(SolveTest, Column)
{
    Ready ready = square();
    const Matrix &columns = ready.form.columns;
    Solves solves(ready.form);
    for (const Index entering : kNonbasic)
    {
        ASSERT_EQ(solves.column(ready.run.factor, entering), Next::Continue);
        expect_near(combined(columns, ready.run.basis, solves.column()),
                    dense_column(columns, entering));
    }
}

TEST(SolveTest, Flips)
{
    Ready ready = square();
    Basis &basis = ready.run.basis;
    basis.move(3, Status::Upper);
    Solves solves(ready.form);
    const std::vector<Index> flipped{0, 3};
    const auto &bounds = ready.form.bounds;
    ASSERT_EQ(solves.flips(ready.run.factor, bounds, basis.statuses(), flipped), Next::Continue);
    expect_near(combined(ready.form.columns, basis, solves.flips()), Reals{6.0, 0.0, 5.0});
    ASSERT_EQ(solves.flips(ready.run.factor, bounds, basis.statuses(), {}), Next::Continue);
    expect_near(solves.flips(), Reals(3, 0.0));
    const std::vector<Index> endless{6};
    EXPECT_EQ(solves.flips(ready.run.factor, bounds, basis.statuses(), endless), Next::Reject);
}

TEST(SolveTest, Tau)
{
    Ready ready = square();
    Solves solves(ready.form);
    ASSERT_EQ(solves.row(ready.run.factor, 0), Next::Continue);
    ASSERT_EQ(solves.tau(ready.run.factor), Next::Continue);
    expect_near(combined(ready.form.columns, ready.run.basis, solves.tau()), solves.rho());
}
