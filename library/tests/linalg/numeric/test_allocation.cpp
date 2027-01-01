#include "allocations.hpp"
#include "core/numbers.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::to_size;
using biyos::linalg::numeric::Shelf;
using biyos::linalg::numeric::Stack;
using biyos::linalg::numeric::Store;
using biyos::test::held;
using biyos::test::most;
using biyos::test::watch;

constexpr Offset kRoom = 1000;
constexpr Index kSize = 10;

std::vector<Shelf> shelves_of(Offset room)
{
    return {
        {.room = {.values = room, .rows = room, .stack = 0, .held = 0, .front = kSize}, .base = 0}};
}

}

TEST(AllocationTest, Store)
{
    const std::vector<Shelf> first = shelves_of(kRoom);
    const std::vector<Shelf> second = shelves_of(2 * kRoom);
    watch(to_size(kRoom) * sizeof(Index));
    Store store;
    store.reserve(first, kSize, 1);
    store.reserve(second, kSize, 1);
    EXPECT_EQ(held(), 2U);
    EXPECT_EQ(most(), 2U);
    watch(0);
}

TEST(AllocationTest, Stack)
{
    watch(to_size(kRoom) * sizeof(Real));
    Stack stack;
    stack.reserve(kRoom);
    stack.reserve(2 * kRoom);
    EXPECT_EQ(held(), 1U);
    EXPECT_EQ(most(), 1U);
    watch(0);
}
