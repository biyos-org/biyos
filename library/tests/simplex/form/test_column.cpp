#include "bases.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "simplex/form/column.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <vector>

namespace
{

using biyos::kInfinity;
using biyos::Real;
using biyos::simplex::add_column;
using biyos::simplex::dot_column;
using biyos::simplex::Matrix;
using biyos::simplex::squared_norm;
using biyos::simplex::Sum;
using biyos::test::matrix_of;

using Reals = std::vector<Real>;

constexpr Real kEpsilon = std::numeric_limits<Real>::epsilon();

const Matrix kThree = matrix_of(3, {{{0, 2.0}, {2, -3.0}}, {}});

}

TEST(ColumnTest, Dot)
{
    const Reals y{5.0, 7.0, 4.0};
    const Sum sum = dot_column(kThree, 0, y);
    EXPECT_EQ(sum.value, -2.0);
    EXPECT_EQ(sum.magnitude, 22.0);
    EXPECT_EQ(sum.terms, 2);
    EXPECT_EQ(dot_column(kThree, 1, y).terms, 0);
    EXPECT_EQ(dot_column(kThree, 1, y).value, 0.0);
    EXPECT_EQ(dot_column(kThree, 3, y).value, -7.0);
    EXPECT_EQ(dot_column(kThree, 3, y).magnitude, 7.0);
}

TEST(ColumnTest, Add)
{
    Reals y{1.0, 1.0, 1.0};
    add_column(kThree, 0, 2.0, y);
    EXPECT_EQ(y, Reals({5.0, 1.0, -5.0}));
    add_column(kThree, 1, 2.0, y);
    EXPECT_EQ(y, Reals({5.0, 1.0, -5.0}));
    add_column(kThree, 4, 2.0, y);
    EXPECT_EQ(y, Reals({5.0, 1.0, -7.0}));
}

TEST(ColumnTest, Norm)
{
    EXPECT_EQ(squared_norm(kThree, 0), 13.0);
    EXPECT_EQ(squared_norm(kThree, 1), 0.0);
    EXPECT_EQ(squared_norm(kThree, 2), 1.0);
}

TEST(ColumnTest, Product)
{
    Sum sum;
    sum.add_product(0.0, 3.0);
    sum.add_product(kInfinity, -0.0);
    EXPECT_EQ(sum.value, 0.0);
    EXPECT_EQ(sum.audited().noise, 0.0);
    sum.add_product(2.0, -3.0);
    EXPECT_EQ(sum.value, -6.0);
    EXPECT_EQ(sum.magnitude, 6.0);
    EXPECT_EQ(sum.terms, 3);
    sum.add_product(2.0, 3.0);
    EXPECT_EQ(sum.value, 0.0);
    EXPECT_EQ(sum.magnitude, 12.0);
}

TEST(ColumnTest, Exact)
{
    Sum product;
    product.add_product(3.0, -5.0);
    product.add(15.0);
    EXPECT_EQ(product.audited().noise, 0.0);
    EXPECT_GT(product.charged().noise, 0.0);
    product.add_product(0.1, 0.1);
    EXPECT_EQ(product.audited().noise, product.charged().noise);
    Sum sum;
    sum.add(1.0);
    sum.add(0x1p-60);
    sum.add(-1.0);
    EXPECT_EQ(sum.value, 0.0);
    EXPECT_GT(sum.audited().noise, 0x1p-60);
}

TEST(ColumnTest, Charged)
{
    Sum sum;
    EXPECT_LT(sum.charged().noise, (std::numeric_limits<Real>::min)());
    for (int k = 0; k < 10; ++k)
    {
        sum.add(0.1);
    }
    EXPECT_NE(sum.value, 1.0);
    EXPECT_NEAR(sum.value, 1.0, sum.charged().noise);
    EXPECT_LT(sum.charged().noise, 20.0 * kEpsilon);
}

TEST(ColumnTest, Reach)
{
    Sum sum;
    sum.add(-3.0);
    EXPECT_EQ(sum.reach(), 3.0);
    sum.add(-0.1);
    EXPECT_EQ(sum.reach(), 3.1 + sum.audited().noise);
    EXPECT_GT(sum.reach(), 3.1);
}
