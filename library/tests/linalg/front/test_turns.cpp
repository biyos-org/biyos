#include "linalg/front/turns.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/window.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/sparse/block.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::Index;
using biyos::linalg::Block;
using biyos::linalg::Native;
using biyos::linalg::tile_of;
using biyos::linalg::Turns;
using biyos::linalg::Window;

constexpr Index kSummed = 8;
constexpr Index kOwn = 5;

Window::Room room_for(Index rows)
{
    Window::Room room;
    room.prepare(rows);
    return room;
}

class TurnTest : public testing::Test
{
  protected:
    TurnTest() { turns_.start(kOwn); }

    Block front_{kSummed, kSummed};
    Window::Room room_ = room_for(kSummed);
    Native kernel_;
    Window window_{kernel_, tile_of(front_), kSummed, room_};
    Turns turns_;
};

}

TEST_F(TurnTest, Order)
{
    for (Index column = 0; column < kOwn; ++column)
    {
        EXPECT_EQ(turns_.next(window_), column);
    }
    EXPECT_EQ(turns_.next(window_), Turns::kNone);
    turns_.start(1);
    EXPECT_EQ(turns_.next(window_), 0);
    EXPECT_EQ(turns_.next(window_), Turns::kNone);
}

TEST_F(TurnTest, Finished)
{
    window_.exchange(0, 3);
    window_.exchange(1, 2);
    window_.skip();
    window_.skip();
    EXPECT_EQ(turns_.next(window_), 0);
    EXPECT_EQ(turns_.next(window_), 1);
    EXPECT_EQ(turns_.next(window_), 4);
    EXPECT_EQ(turns_.next(window_), Turns::kNone);
}
