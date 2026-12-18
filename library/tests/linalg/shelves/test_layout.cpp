#include "linalg/shelves/layout.hpp"

#include "core/numbers.hpp"
#include "linalg/numeric/budget.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Offset;
using biyos::linalg::kTopLane;
using biyos::linalg::Layout;
using biyos::linalg::layout_of;
using biyos::linalg::numeric::Room;

constexpr Offset kSmall = 26;
constexpr Offset kHeld = 2;
constexpr Offset kLarge = 400;
constexpr Offset kRoot = 1;

Room room_of(Offset stack, Offset held)
{
    return {.values = 0, .rows = 0, .stack = stack, .held = held, .front = 0};
}

std::vector<Room> mixed()
{
    std::vector<Room> tasks(4, room_of(kSmall, kHeld));
    tasks.push_back(room_of(kLarge, kRoot));
    return tasks;
}

}

TEST(LayoutTest, Lanes)
{
    const Layout layout{.threshold = kSmall, .top = kLarge};
    EXPECT_EQ(layout.lane(kTopLane), kLarge);
    EXPECT_EQ(layout.lane(kTopLane + 1), kSmall);
    EXPECT_FALSE(layout.in_place(room_of(kSmall, kHeld)));
    EXPECT_TRUE(layout.in_place(room_of(kSmall + 1, kHeld)));
    EXPECT_EQ(layout.held(room_of(kSmall, kHeld)), kHeld);
    EXPECT_EQ(layout.held(room_of(kLarge, kRoot)), kLarge);
}

TEST(LayoutTest, Mixed)
{
    const std::vector<Room> tasks = mixed();
    EXPECT_EQ(layout_of(tasks, kRoot, 1).threshold, kLarge);
    EXPECT_EQ(layout_of(tasks, kRoot, 2).threshold, kSmall);
    EXPECT_EQ(layout_of(tasks, kRoot, 8).threshold, 0);
}

TEST(LayoutTest, Tie)
{
    const std::vector<Room> tasks{room_of(kSmall, 0)};
    EXPECT_EQ(layout_of(tasks, kSmall, 2).threshold, 0);
}

TEST(LayoutTest, Order)
{
    const std::vector<Room> tasks{room_of(8, 4), room_of(4, 1), room_of(4, 1)};
    EXPECT_EQ(layout_of(tasks, 0, 1).threshold, 4);
}

TEST(LayoutTest, Empty)
{
    const Layout layout = layout_of({}, kLarge, 1);
    EXPECT_EQ(layout.threshold, 0);
    EXPECT_EQ(layout.lane(kTopLane), kLarge);
}
