#include "linalg/residual/symmetric.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "entries.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Real;
using biyos::linalg::Matrix;
using biyos::linalg::Symmetric;
using biyos::test::assemble;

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

TEST_F(SymmetricTest, Absolute)
{
    symmetric_.apply_abs(x_, y_);
    const std::vector<Real> expected{4.0, 19.0, 23.0};
    EXPECT_TRUE(std::ranges::equal(y_, expected, identical));
}

}
