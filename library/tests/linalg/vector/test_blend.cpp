#include "linalg/vector/blend.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Real;
using biyos::linalg::blend;

using Reals = std::vector<Real>;

}

TEST(BlendTest, Ends)
{
    const Reals from{1.0, -2.0};
    const Reals to{3.0, 4.0};
    Reals out(2);
    blend(from, to, 0.0, out);
    EXPECT_EQ(out, from);
    blend(from, to, 1.0, out);
    EXPECT_EQ(out, to);
}

TEST(BlendTest, Between)
{
    const Reals from{1.0, -2.0};
    const Reals to{3.0, 4.0};
    Reals out(2);
    blend(from, to, 0.25, out);
    EXPECT_EQ(out, (Reals{1.5, -0.5}));
    blend(from, to, 2.0, out);
    EXPECT_EQ(out, (Reals{5.0, 10.0}));
}

TEST(BlendTest, Empty)
{
    Reals out;
    blend({}, {}, 0.5, out);
    EXPECT_TRUE(out.empty());
}
