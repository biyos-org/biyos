#include "linalg/residual/symmetric.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "entries.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <span>
#include <type_traits>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Real;
using biyos::linalg::Matrix;
using biyos::linalg::Pattern;
using biyos::linalg::Symmetric;
using biyos::test::assemble;

using Values = std::span<const Real>;

class SymmetricTest : public testing::Test
{
  protected:
    Matrix matrix_ =
        assemble(3, {{0, 0, 2.0}, {1, 0, -1.0}, {1, 1, 3.0}, {2, 1, 4.0}, {2, 2, -5.0}});
    Symmetric symmetric_{matrix_};
    std::vector<Real> x_{1.0, 2.0, 3.0};
    std::vector<Real> y_{7.0, 7.0, 7.0};
};

TEST_F(SymmetricTest, Apply)
{
    symmetric_.apply(x_, y_);
    const std::vector<Real> expected{0.0, 17.0, -7.0};
    EXPECT_TRUE(std::ranges::equal(y_, expected, identical));
}

TEST_F(SymmetricTest, Values)
{
    std::vector<Real> values(matrix_.values().begin(), matrix_.values().end());
    const Symmetric product(matrix_.pattern(), values);
    values[0] = 1.0;
    product.apply(x_, y_);
    const std::vector<Real> expected{-1.0, 17.0, -7.0};
    EXPECT_TRUE(std::ranges::equal(y_, expected, identical));
}

TEST_F(SymmetricTest, Sizes)
{
    EXPECT_THROW(Symmetric(matrix_.pattern(), x_), biyos::Error);
}

TEST_F(SymmetricTest, Temporary)
{
    EXPECT_TRUE((std::is_constructible_v<Symmetric, const Pattern &, Values>));
    EXPECT_FALSE((std::is_constructible_v<Symmetric, Pattern, Values>));
}

TEST_F(SymmetricTest, Magnitudes)
{
    const std::vector<Real> x{1.0, -2.0, 3.0};
    std::vector<Real> magnitudes{7.0, 7.0, 7.0};
    symmetric_.apply(x, {.values = y_, .magnitudes = magnitudes});
    const std::vector<Real> expected{4.0, 5.0, -23.0};
    const std::vector<Real> sizes{4.0, 19.0, 23.0};
    EXPECT_TRUE(std::ranges::equal(y_, expected, identical));
    EXPECT_TRUE(std::ranges::equal(magnitudes, sizes, identical));
}

}
