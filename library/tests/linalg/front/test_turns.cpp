#include "linalg/front/turns.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::linalg::Turns;

class TurnTest : public testing::Test
{
  protected:
    TurnTest()
    {
        turns_.prepare(5);
        turns_.start(4);
    }

    Index next(const std::vector<Index> &permutation, Index first, Index end)
    {
        return turns_.next(permutation, first, end);
    }

    void refuse_all(Index first)
    {
        for (Index column = 0; column < 4; ++column)
        {
            turns_.refuse(column, first);
        }
    }

    Turns turns_;
};

}

TEST_F(TurnTest, Untried)
{
    EXPECT_EQ(next({3, 1, 2, 0}, 0, 0), 3);
    turns_.refuse(0, 0);
    EXPECT_EQ(next({0, 3, 2, 1}, 0, 1), 3);
    turns_.refuse(1, 0);
    EXPECT_EQ(next({0, 1, 3, 2}, 0, 2), 3);
    turns_.refuse(2, 0);
    EXPECT_EQ(next({0, 1, 3, 2}, 0, 3), 2);
}

TEST_F(TurnTest, Partner)
{
    EXPECT_EQ(next({0, 1, 2, 3}, 0, 0), 0);
    EXPECT_EQ(next({0, 1, 3, 2}, 2, 2), 3);
}

TEST_F(TurnTest, Window)
{
    turns_.refuse(1, 0);
    EXPECT_EQ(next({0, 1, 2, 3}, 1, 2), 1);
    EXPECT_EQ(next({0, 2, 1, 3}, 1, 3), 2);
    EXPECT_EQ(next({0, 1, 2, 3}, 1, 1), 2);
}

TEST_F(TurnTest, Refused)
{
    refuse_all(1);
    EXPECT_EQ(next({0, 1, 2, 3}, 1, 1), Turns::kNone);
    EXPECT_EQ(next({0, 1, 2, 3}, 1, 4), Turns::kNone);
    EXPECT_EQ(next({0, 1, 2, 3}, 2, 4), 2);
}

TEST_F(TurnTest, Again)
{
    refuse_all(0);
    EXPECT_EQ(next({0, 1, 2, 3}, 0, 4), Turns::kNone);
    turns_.start(2);
    EXPECT_EQ(next({0, 1}, 0, 0), 0);
    EXPECT_EQ(next({0, 1}, 2, 2), Turns::kNone);
}
