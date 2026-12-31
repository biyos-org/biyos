#include "linalg/numeric/stack.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::linalg::Tile;
using biyos::linalg::numeric::Stack;
using biyos::test::failure;

std::uint64_t bits(Real value)
{
    return std::bit_cast<std::uint64_t>(value);
}

void fill(Tile<Real> tile)
{
    for (Index j = 0; j < tile.columns(); ++j)
    {
        for (Index i = 0; i < tile.rows(); ++i)
        {
            tile.at(i, j) = 10.0 * i + j + 1.0;
        }
    }
}

}

TEST(StackTest, Open)
{
    Stack stack;
    stack.reserve(20);
    const Tile<Real> front = stack.open({3, 3});
    EXPECT_EQ(front.rows(), 3);
    EXPECT_EQ(front.columns(), 3);
    EXPECT_EQ(front.stride(), 3);
    EXPECT_EQ(stack.top(), Offset{0});
    EXPECT_EQ(stack.peak(), Offset{9});
    fill(front);
    const Tile<Real> again = stack.open({4, 4});
    EXPECT_EQ(again.at(2, 2), 0.0);
    EXPECT_EQ(again.at(3, 3), 0.0);
    EXPECT_EQ(stack.peak(), Offset{16});
    EXPECT_EQ(stack.open({0, 0}).stride(), 1);
    EXPECT_EQ(stack.peak(), Offset{16});
}

TEST(StackTest, Settle)
{
    Stack stack;
    stack.reserve(30);
    const Tile<Real> child = stack.open({2, 2});
    fill(child);
    stack.settle(0, child.part(1, 1, {1, 1}));
    EXPECT_EQ(stack.top(), Offset{1});
    EXPECT_EQ(stack.block(0, {1, 1}).at(0, 0), 12.0);
    const Tile<Real> front = stack.open({4, 4});
    EXPECT_EQ(front.data() - child.data(), 1);
    fill(front);
    stack.settle(0, front.part(1, 1, {3, 3}));
    EXPECT_EQ(stack.top(), Offset{9});
    EXPECT_EQ(stack.peak(), Offset{17});
    const Tile<const Real> block = stack.block(0, {3, 3});
    for (Index j = 0; j < 3; ++j)
    {
        for (Index i = j; i < 3; ++i)
        {
            EXPECT_EQ(block.at(i, j), 10.0 * (i + 1) + j + 2.0);
        }
    }
}

TEST(StackTest, Place)
{
    Stack stack;
    stack.reserve(30);
    const Tile<Real> front = stack.open({3, 3});
    fill(front);
    stack.settle(0, front.part(0, 0, {3, 3}));
    EXPECT_EQ(stack.top(), Offset{9});
    EXPECT_EQ(stack.block(0, {3, 3}).at(2, 1), 22.0);
    stack.settle(0, front.part(3, 3, {0, 0}));
    EXPECT_EQ(stack.top(), Offset{0});
}

TEST(StackTest, Panel)
{
    Stack stack;
    stack.reserve(20);
    stack.settle(0, stack.open({1, 1}));
    const Tile<Real> front = stack.open({5, 3});
    EXPECT_EQ(front.rows(), 5);
    EXPECT_EQ(front.columns(), 3);
    EXPECT_EQ(front.stride(), 5);
    EXPECT_EQ(stack.peak(), Offset{16});
    fill(front);
    stack.settle(0, front.part(1, 1, {4, 2}));
    EXPECT_EQ(stack.top(), Offset{8});
    const Tile<const Real> block = stack.block(0, {4, 2});
    EXPECT_EQ(block.stride(), 4);
    for (Index j = 0; j < 2; ++j)
    {
        for (Index i = j; i < 4; ++i)
        {
            EXPECT_EQ(block.at(i, j), 10.0 * (i + 1) + j + 2.0);
        }
    }
    stack.settle(0, front.part(3, 3, {2, 0}));
    EXPECT_EQ(stack.top(), Offset{0});
    EXPECT_EQ(stack.block(0, {2, 0}).columns(), 0);
}

TEST(StackTest, Clear)
{
    Stack stack;
    stack.reserve(9);
    stack.settle(0, stack.open({3, 3}));
    stack.clear();
    EXPECT_EQ(stack.top(), Offset{0});
    EXPECT_EQ(stack.peak(), Offset{0});
}

TEST(StackTest, Capacity)
{
    Stack stack;
    stack.reserve(8);
    EXPECT_EQ(stack.capacity(), Offset{8});
    EXPECT_EQ(failure([&] { stack.open({3, 3}); }, ErrorKind::Internal),
              "internal error: contribution stack: front is past the capacity");
    stack.reserve(9);
    EXPECT_EQ(stack.open({3, 3}).rows(), 3);
}

TEST(StackTest, Take)
{
    Stack source;
    source.reserve(16);
    const Tile<Real> front = source.open({3, 3});
    fill(front);
    source.settle(0, front.part(1, 1, {2, 2}));
    Stack held;
    held.reserve(4);
    EXPECT_TRUE(held.take(source));
    EXPECT_EQ(held.top(), Offset{4});
    EXPECT_EQ(bits(held.block(0, {2, 2}).at(1, 1)), bits(source.block(0, {2, 2}).at(1, 1)));
    EXPECT_EQ(bits(held.block(0, {2, 2}).at(1, 0)), bits(source.block(0, {2, 2}).at(1, 0)));
    held.reserve(3);
    EXPECT_FALSE(held.take(source));
    EXPECT_EQ(held.top(), Offset{0});
}

TEST(StackTest, Keep)
{
    Stack stack;
    stack.reserve(16);
    const Tile<Real> front = stack.open({3, 3});
    fill(front);
    stack.settle(0, front.part(1, 1, {2, 2}));
    const Real kept = stack.block(0, {2, 2}).at(1, 1);
    EXPECT_TRUE(stack.take(stack));
    EXPECT_EQ(stack.top(), Offset{4});
    EXPECT_EQ(bits(stack.block(0, {2, 2}).at(1, 1)), bits(kept));
}
