#include "contract.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "registered.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <memory>
#include <ranges>
#include <span>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Real;
using biyos::to_size;
using biyos::presolve::Entry;
using biyos::presolve::Matrix;
using biyos::presolve::Multipliers;
using biyos::presolve::Presolver;
using biyos::presolve::Reduction;
using biyos::presolve::Step;
using biyos::test::column;
using biyos::test::Contract;
using biyos::test::Line;
using biyos::test::presolve_env;
using biyos::test::reduction_of;
using biyos::test::registered;

constexpr std::array<Real, 4> kGradient{2.0, -1.0, -2.0, 1.0};
constexpr std::array<Real, 3> kRowsAtSolution{-1.0, 0.0, 0.0};
constexpr std::array<Real, 4> kBoundsAtSolution{3.0, 0.0, 0.0, 1.0};
constexpr Index kBooked = 3;

Reduction every_brick_fires()
{
    const std::array columns{column(1.0, 1.0),
                             column(0.0, 4.0),
                             column(0.0, 4.0),
                             column(2.0, 2.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0},
                       {.variable = 1, .coefficient = 1.0},
                       {.variable = 2, .coefficient = 2.0}},
             .lower = -kInfinity,
             .upper = 6.0},
        Line{.constant = 1.5,
             .terms = {{.variable = 1, .coefficient = -0.0}},
             .lower = 1.0,
             .upper = 2.0},
        Line{.constant = 0.0,
             .terms = {{.variable = kBooked, .coefficient = 1.0}},
             .lower = 1.0,
             .upper = 3.0},
    };
    Reduction reduction = reduction_of(biyos::test::model_of(columns, lines));
    reduction.matrix.book(kBooked);
    return reduction;
}

std::vector<Real> residual_of(const Matrix &matrix, const Multipliers &multipliers)
{
    std::vector<Real> residual(kGradient.begin(), kGradient.end());
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        for (const Entry &entry : matrix.row_entries(i))
        {
            residual[to_size(entry.index)] -= entry.coefficient * multipliers.rows[to_size(i)];
        }
    }
    for (std::size_t j = 0; j < residual.size(); ++j)
    {
        residual[j] -= multipliers.bounds[j];
    }
    return residual;
}

bool same(std::span<const Real> a, std::span<const Real> b)
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (std::size_t k = 0; k < a.size(); ++k)
    {
        if (!identical(a[k], b[k]))
        {
            return false;
        }
    }
    return true;
}

class ReductionTest : public Contract<Presolver, presolve_env>
{
  protected:
    ReductionTest()
    {
        biyos::presolve::Queue changes;
        brick_->reduce({.rows = {0, 1, 2}, .columns = {0, 1, 2, 3}}, reduction_, changes);
    }

    void forward(const Multipliers &multipliers) const
    {
        for (const Step &step : reduction_.steps)
        {
            brick_->forward(reduction_.matrix, step, multipliers);
        }
    }

    void undo(const Multipliers &multipliers) const
    {
        for (const Step &step : std::views::reverse(reduction_.steps))
        {
            brick_->undo(reduction_.matrix, step, multipliers);
        }
    }

    std::unique_ptr<Presolver> brick_ = made();
    Reduction reduction_ = every_brick_fires();
};

}

TEST_P(ReductionTest, Fires)
{
    EXPECT_FALSE(reduction_.steps.empty());
    EXPECT_FALSE(reduction_.conflict.has_value());
}

TEST_P(ReductionTest, KnownPoint)
{
    std::array<Real, 3> lambda = kRowsAtSolution;
    std::array<Real, 4> z = kBoundsAtSolution;
    const Multipliers multipliers{.rows = lambda, .bounds = z};
    forward(multipliers);
    undo(multipliers);
    EXPECT_TRUE(same(lambda, kRowsAtSolution));
    EXPECT_TRUE(same(z, kBoundsAtSolution));
}

TEST_P(ReductionTest, Residual)
{
    std::array<Real, 3> lambda{0.5, 0.25, 0.375};
    std::array<Real, 4> z{0.75, -0.5, 0.125, 0.25};
    const Multipliers multipliers{.rows = lambda, .bounds = z};
    const std::vector<Real> before = residual_of(reduction_.matrix, multipliers);
    forward(multipliers);
    for (Index i = 0; i < reduction_.matrix.n_rows(); ++i)
    {
        if (!reduction_.matrix.row(i).kept)
        {
            EXPECT_TRUE(identical(lambda[to_size(i)], 0.0)) << i;
        }
    }
    EXPECT_TRUE(same(residual_of(reduction_.matrix, multipliers), before));
    undo(multipliers);
    EXPECT_TRUE(same(residual_of(reduction_.matrix, multipliers), before));
}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         ReductionTest,
                         testing::ValuesIn(registered<Presolver, presolve_env>()),
                         biyos::test::brick_name);
