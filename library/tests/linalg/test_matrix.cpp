#include "linalg/sparse/matrix.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Real;
using biyos::linalg::Matrix;
using biyos::linalg::Pattern;
using biyos::test::refusal;

Pattern pattern()
{
    return {3, {0, 2, 3, 4}, {0, 2, 1, 2}};
}

}

TEST(MatrixTest, Values)
{
    const Matrix matrix(pattern(), {4.0, -1.0, 0.0, 2.5});
    EXPECT_EQ(matrix.pattern().entries(), 4);
    EXPECT_EQ(std::vector<Real>(matrix.values().begin(), matrix.values().end()),
              (std::vector<Real>{4.0, -1.0, 0.0, 2.5}));
}

TEST(MatrixTest, Count)
{
    EXPECT_EQ(refusal([] { Matrix(pattern(), {1.0, 2.0, 3.0}); }),
              "invalid argument: matrix: 3 values for 4 entries");
    EXPECT_EQ(refusal([] { Matrix(pattern(), {1.0, 2.0, 3.0, 4.0, 5.0}); }),
              "invalid argument: matrix: 5 values for 4 entries");
}
