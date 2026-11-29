#include "linalg/sparse/permutation.hpp"

#include "core/numbers.hpp"
#include "held.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using biyos::Index;
using biyos::linalg::Permutation;
using biyos::test::held;
using biyos::test::refusal;

std::string refused(std::vector<Index> order)
{
    return refusal([&] { Permutation{order}; });
}

}

TEST(PermutationTest, Inverse)
{
    const Permutation permutation({2, 0, 3, 1});
    EXPECT_EQ(permutation.size(), 4);
    EXPECT_EQ(held(permutation.order()), (std::vector<Index>{2, 0, 3, 1}));
    EXPECT_EQ(held(permutation.inverse()), (std::vector<Index>{1, 3, 0, 2}));
}

TEST(PermutationTest, Empty)
{
    const Permutation permutation({});
    EXPECT_EQ(permutation.size(), 0);
    EXPECT_TRUE(permutation.inverse().empty());
}

TEST(PermutationTest, Range)
{
    EXPECT_EQ(refused({0, 3, 1}), "invalid argument: position 1: index 3 out of range");
    EXPECT_EQ(refused({0, 1, 2, -1}), "invalid argument: position 3: index -1 out of range");
}

TEST(PermutationTest, Repeated)
{
    EXPECT_EQ(refused({1, 0, 1}), "invalid argument: position 2: repeated index 1");
    EXPECT_EQ(refused({0, 0}), "invalid argument: position 1: repeated index 0");
}
