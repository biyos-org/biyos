#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <optional>

namespace
{

using biyos::identical;
using biyos::Model;
using biyos::Real;
using biyos::presolve::binding;
using biyos::presolve::Matrix;
using biyos::presolve::Multipliers;
using biyos::presolve::Side;
using biyos::test::column;
using biyos::test::Line;
using biyos::test::model_of;

Model two_rows()
{
    const std::array columns{column(0.0, 1.0), column(0.0, 1.0), column(0.0, 1.0)};
    const std::array lines{Line{.constant = 0.0,
                                .terms = {{.variable = 0, .coefficient = 2.0},
                                          {.variable = 1, .coefficient = 0.0},
                                          {.variable = 2, .coefficient = 3.0}},
                                .lower = 0.0,
                                .upper = 1.0},
                           Line{.constant = 0.0,
                                .terms = {{.variable = 1, .coefficient = 4.0}},
                                .lower = 0.0,
                                .upper = 1.0}};
    return model_of(columns, lines);
}

}

TEST(BindingTest, SideBySign)
{
    EXPECT_EQ(binding(0.5), Side::Lower);
    EXPECT_EQ(binding(-0.5), Side::Upper);
}

TEST(BindingTest, NoSide)
{
    EXPECT_EQ(binding(0.0), std::nullopt);
    EXPECT_EQ(binding(-0.0), std::nullopt);
    EXPECT_EQ(binding(std::numeric_limits<Real>::quiet_NaN()), std::nullopt);
}

TEST(TransferTest, MovesRowIntoBounds)
{
    const Matrix matrix(two_rows());
    std::array<Real, 2> lambda{1.0, 7.0};
    std::array<Real, 3> z{0.5, 0.25, -1.0};
    biyos::presolve::transfer(matrix, 0, 0.5, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 1.5));
    EXPECT_TRUE(identical(lambda[1], 7.0));
    EXPECT_TRUE(identical(z[0], -0.5));
    EXPECT_TRUE(identical(z[1], 0.25));
    EXPECT_TRUE(identical(z[2], -2.5));
}

TEST(TransferTest, KeepsStationarity)
{
    const Matrix matrix(two_rows());
    std::array<Real, 2> lambda{1.0, 7.0};
    std::array<Real, 3> z{0.5, 0.25, -1.0};
    biyos::presolve::transfer(matrix, 0, -1.0, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(2.0 * lambda[0] + z[0], 2.5));
    EXPECT_TRUE(identical(4.0 * lambda[1] + z[1], 28.25));
    EXPECT_TRUE(identical(3.0 * lambda[0] + z[2], 2.0));
}

TEST(TransferTest, Drop)
{
    const Matrix matrix(two_rows());
    std::array<Real, 2> lambda{1.0, 7.0};
    std::array<Real, 3> z{0.5, 0.25, -1.0};
    biyos::presolve::drop(matrix, 1, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[1], 0.0));
    EXPECT_TRUE(identical(z[1], 28.25));
    EXPECT_TRUE(identical(lambda[0], 1.0));
    EXPECT_TRUE(identical(z[0], 0.5));
}
