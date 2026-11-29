#include "linalg/sparse/block.hpp"

#include "core/numbers.hpp"
#include "held.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Real;
using biyos::linalg::Block;
using biyos::test::held;
using biyos::test::refusal;

}

TEST(BlockTest, Square)
{
    Block block(2, 2);
    block.at(1, 0) = 1.0;
    block.column(1)[0] = 3.0;
    const Block &view = block;
    EXPECT_EQ(held(view.values()), (std::vector<Real>{0.0, 1.0, 3.0, 0.0}));
    EXPECT_EQ(view.at(0, 1), 3.0);
}

TEST(BlockTest, Layout)
{
    Block block(3, 2);
    EXPECT_EQ(block.rows(), 3);
    EXPECT_EQ(block.columns(), 2);
    block.at(2, 0) = 1.5;
    block.at(0, 1) = -2.0;
    block.column(1)[2] = 4.0;
    const Block &view = block;
    EXPECT_EQ(held(view.values()), (std::vector<Real>{0.0, 0.0, 1.5, -2.0, 0.0, 4.0}));
    EXPECT_EQ(held(view.column(0)), (std::vector<Real>{0.0, 0.0, 1.5}));
    EXPECT_EQ(held(view.column(1)), (std::vector<Real>{-2.0, 0.0, 4.0}));
    EXPECT_EQ(view.at(2, 1), 4.0);
    EXPECT_EQ(view.column(1).data(), view.column(0).data() + 3);
    block.values()[4] = 7.0;
    EXPECT_EQ(view.at(1, 1), 7.0);
    EXPECT_EQ(block.values().data(), view.values().data());
}

TEST(BlockTest, Wide)
{
    Block block(2, 3);
    ASSERT_EQ(block.values().size(), 6U);
    block.at(1, 2) = 5.0;
    const Block &view = block;
    EXPECT_EQ(held(view.column(2)), (std::vector<Real>{0.0, 5.0}));
    EXPECT_EQ(view.column(2).data(), view.column(0).data() + 4);
}

TEST(BlockTest, Empty)
{
    const Block block(0, 4);
    EXPECT_EQ(block.columns(), 4);
    EXPECT_TRUE(block.column(3).empty());
}

TEST(BlockTest, Negative)
{
    EXPECT_EQ(refusal([] { Block(-1, 2); }), "invalid argument: block: rows -1 is negative");
    EXPECT_EQ(refusal([] { Block(2, -3); }), "invalid argument: block: columns -3 is negative");
}
