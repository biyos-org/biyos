#include "linalg/numeric/store.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <span>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::Diagonal;
using biyos::linalg::Elimination;
using biyos::linalg::tile_of;
using biyos::linalg::numeric::Panel;
using biyos::linalg::numeric::Room;
using biyos::linalg::numeric::Shelf;
using biyos::linalg::numeric::Store;
using biyos::test::failure;

constexpr Room kRoom{.values = 12, .rows = 6, .stack = 0, .held = 0, .front = 4};
const std::vector<Shelf> kShelves{{.room = kRoom, .base = 0}};
constexpr Room kTop{.values = 10, .rows = 8, .stack = 0, .held = 0, .front = 4};
const std::vector<Shelf> kSplit{{.room = kRoom, .base = 2}, {.room = kTop, .base = 0}};

const std::vector<Index> kPermutation{2, 0, 1};
const std::vector<Real> kMain{5.0, 6.0};
const std::vector<Real> kBelow{0.0, 0.0};
const std::vector<Index> kSizes{1, 1};
const std::vector<Real> kPairMain{2.0, 3.0};
const std::vector<Real> kPairBelow{7.0, 0.0};
const std::vector<Index> kPairSizes{2};

Block front_of(Index n)
{
    Block front(n, n);
    for (Index j = 0; j < n; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            front.at(i, j) = 10.0 * i + j;
        }
    }
    return front;
}

Elimination elimination_of(Index count)
{
    return {.count = count,
            .permutation = kPermutation,
            .d = Diagonal{.main = std::span(kMain).first(biyos::to_size(count)),
                          .below = std::span(kBelow).first(biyos::to_size(count)),
                          .sizes = std::span(kSizes).first(biyos::to_size(count))},
            .counts = {},
            .claim = biyos::linalg::Report::Claim::Exact};
}

Elimination paired()
{
    return {.count = 2,
            .permutation = kPermutation,
            .d = Diagonal{.main = kPairMain, .below = kPairBelow, .sizes = kPairSizes},
            .counts = {},
            .claim = biyos::linalg::Report::Claim::Exact};
}

void expect_diagonal(const Diagonal &d,
                     const std::vector<Real> &main,
                     const std::vector<Real> &below,
                     const std::vector<Index> &sizes)
{
    EXPECT_TRUE(std::ranges::equal(d.main, main));
    EXPECT_TRUE(std::ranges::equal(d.below, below));
    EXPECT_TRUE(std::ranges::equal(d.sizes, sizes));
}

bool same(std::span<const Index> a, const std::vector<Index> &b)
{
    return std::ranges::equal(a, b);
}

void open_with(Store &store, Index shelf, Index node, const std::vector<Index> &rows)
{
    const std::span<Index> opened = store.open(shelf, node, static_cast<Index>(rows.size()), 3);
    ASSERT_EQ(opened.size(), rows.size());
    std::ranges::copy(rows, opened.begin());
}

}

TEST(StoreTest, Reserve)
{
    Store store;
    store.reserve(kShelves, 5, 2);
    EXPECT_EQ(store.nodes(), 2);
    EXPECT_EQ(store.usage(0).values, Offset{0});
    EXPECT_EQ(store.usage(0).rows, Offset{0});
    EXPECT_EQ(store.position(), 0);
    EXPECT_TRUE(store.order().empty());
    EXPECT_TRUE(store.diagonal().main.empty());
    EXPECT_TRUE(store.diagonal().sizes.empty());
}

TEST(StoreTest, Keep)
{
    Store store;
    store.reserve(kShelves, 5, 2);
    open_with(store, 0, 0, {7, 8, 9, 3});
    EXPECT_EQ(store.usage(0).rows, Offset{4});
    const Block front = front_of(4);
    store.keep(0, elimination_of(2), tile_of(front));
    const Panel &panel = store.panel(0);
    EXPECT_EQ(panel.values, Offset{0});
    EXPECT_EQ(panel.rows, Offset{0});
    EXPECT_EQ(panel.front, 4);
    EXPECT_EQ(panel.summed, 3);
    EXPECT_EQ(panel.count, 2);
    EXPECT_EQ(panel.position, 0);
    EXPECT_TRUE(same(store.rows(0), {9, 7, 8, 3}));
    EXPECT_TRUE(same(store.order(), {9, 7}));
    EXPECT_EQ(store.usage(0).values, Offset{8});
    EXPECT_EQ(store.position(), 2);
    const auto factor = store.factor(0);
    EXPECT_EQ(factor.rows(), 4);
    EXPECT_EQ(factor.columns(), 2);
    EXPECT_EQ(factor.stride(), 4);
    for (Index j = 0; j < 2; ++j)
    {
        for (Index i = 0; i < 4; ++i)
        {
            EXPECT_EQ(factor.at(i, j), front.at(i, j));
        }
    }
    EXPECT_TRUE(std::ranges::equal(store.diagonal().main, kMain));
    EXPECT_TRUE(std::ranges::equal(store.diagonal().sizes, kSizes));
}

TEST(StoreTest, Second)
{
    Store store;
    store.reserve(kShelves, 5, 2);
    open_with(store, 0, 0, {7, 8, 9});
    store.keep(0, elimination_of(1), tile_of(front_of(3)));
    open_with(store, 0, 1, {8, 9, 4});
    EXPECT_EQ(store.panel(1).rows, Offset{3});
    const Block front = front_of(3);
    store.keep(1, elimination_of(2), tile_of(front));
    EXPECT_EQ(store.panel(1).values, Offset{3});
    EXPECT_EQ(store.panel(1).position, 1);
    EXPECT_TRUE(same(store.rows(1), {4, 8, 9}));
    EXPECT_TRUE(same(store.order(), {9, 4, 8}));
    EXPECT_EQ(store.factor(1).at(2, 1), front.at(2, 1));
    EXPECT_TRUE(std::ranges::equal(store.diagonal().main, std::vector<Real>{5.0, 5.0, 6.0}));
    EXPECT_TRUE(std::ranges::equal(store.diagonal().sizes, std::vector<Index>{1, 1, 1}));
    store.clear(0);
    EXPECT_EQ(store.usage(0).values, Offset{0});
    EXPECT_EQ(store.usage(0).rows, Offset{0});
    EXPECT_EQ(store.position(), 0);
    EXPECT_TRUE(store.diagonal().sizes.empty());
}

TEST(StoreTest, Capacity)
{
    Store store;
    store.reserve(
        std::vector<Shelf>{
            {.room = {.values = 7, .rows = 4, .stack = 0, .held = 0, .front = 4}, .base = 0}},
        5,
        2);
    EXPECT_EQ(failure([&] { store.open(0, 0, 5, 3); }, ErrorKind::Internal),
              "internal error: factor store: rows are past the capacity");
    open_with(store, 0, 0, {7, 8, 9, 3});
    EXPECT_EQ(failure([&] { store.keep(0, elimination_of(2), tile_of(front_of(4))); },
                      ErrorKind::Internal),
              "internal error: factor store: values are past the capacity");
}

TEST(StoreTest, Join)
{
    Store store;
    store.reserve(kSplit, 5, 3);
    open_with(store, 0, 0, {7, 8, 9});
    store.keep(0, elimination_of(2), tile_of(front_of(3)));
    EXPECT_EQ(store.panel(0).position, 2);
    EXPECT_EQ(store.usage(0).values, Offset{6});
    EXPECT_EQ(store.position(), 0);
    EXPECT_TRUE(store.order().empty());
    store.join(0, std::vector<Index>{0});
    EXPECT_EQ(store.panel(0).position, 0);
    EXPECT_EQ(store.position(), 2);
    open_with(store, 1, 1, {1, 3, 4});
    EXPECT_EQ(store.panel(1).rows, Offset{6});
    store.keep(1, elimination_of(1), tile_of(front_of(3)));
    EXPECT_EQ(store.panel(1).values, Offset{12});
    EXPECT_EQ(store.panel(1).position, 2);
    EXPECT_EQ(store.usage(1).values, Offset{3});
    EXPECT_EQ(store.usage(1).rows, Offset{3});
    EXPECT_TRUE(same(store.rows(0), {9, 7, 8}));
    EXPECT_TRUE(same(store.rows(1), {4, 1, 3}));
    EXPECT_TRUE(same(store.order(), {9, 7, 4}));
    EXPECT_TRUE(std::ranges::equal(store.diagonal().main, std::vector<Real>{5.0, 6.0, 5.0}));
    EXPECT_TRUE(std::ranges::equal(store.diagonal().sizes, std::vector<Index>{1, 1, 1}));
    store.clear(1);
    EXPECT_EQ(store.usage(0).values, Offset{6});
    EXPECT_EQ(store.usage(1).values, Offset{0});
    EXPECT_EQ(store.position(), 0);
}

TEST(StoreTest, Diagonal)
{
    Store store;
    store.reserve(kSplit, 5, 3);
    open_with(store, 0, 0, {7, 8, 9});
    store.keep(0, paired(), tile_of(front_of(3)));
    open_with(store, 1, 1, {1, 3, 4});
    store.keep(1, elimination_of(1), tile_of(front_of(3)));
    expect_diagonal(store.diagonal(0), kPairMain, kPairBelow, kPairSizes);
    expect_diagonal(store.diagonal(1), {5.0}, {0.0}, {1});
    store.join(0, std::vector<Index>{0});
    open_with(store, 1, 2, {1, 3, 4});
    store.keep(2, elimination_of(2), tile_of(front_of(3)));
    expect_diagonal(store.diagonal(0), kPairMain, kPairBelow, kPairSizes);
    expect_diagonal(store.diagonal(1), {5.0}, {0.0}, {1});
    expect_diagonal(store.diagonal(2), kMain, kBelow, kSizes);
}

TEST(StoreTest, Region)
{
    Store store;
    store.reserve(kSplit, 5, 3);
    EXPECT_EQ(failure([&] { store.open(0, 0, 7, 3); }, ErrorKind::Internal),
              "internal error: factor store: rows are past the capacity");
    open_with(store, 1, 1, {1, 3, 4, 5});
    store.keep(1, elimination_of(2), tile_of(front_of(4)));
    open_with(store, 1, 2, {6, 7, 8});
    EXPECT_EQ(failure([&] { store.keep(2, elimination_of(2), tile_of(front_of(3))); },
                      ErrorKind::Internal),
              "internal error: factor store: values are past the capacity");
}
