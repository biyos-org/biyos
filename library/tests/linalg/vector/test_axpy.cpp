#include "linalg/vector/axpy.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Real;
using biyos::linalg::axpy;

using Reals = std::vector<Real>;

}

TEST(AxpyTest, Adds)
{
    const Reals x{1.0, -2.0};
    Reals y{3.0, 4.0};
    axpy(0.0, x, y);
    EXPECT_EQ(y, (Reals{3.0, 4.0}));
    axpy(-0.5, x, y);
    EXPECT_EQ(y, (Reals{2.5, 5.0}));
}

TEST(AxpyTest, Empty)
{
    Reals y;
    axpy(2.0, {}, y);
    EXPECT_TRUE(y.empty());
}
