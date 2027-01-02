#include "linalg/front/refusals.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/turns.hpp"
#include "linalg/front/window.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/sparse/block.hpp"
#include "tiles/tiles.hpp"

#include <gtest/gtest.h>

#include <span>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::Native;
using biyos::linalg::Refusal;
using biyos::linalg::Refusals;
using biyos::linalg::tile_of;
using biyos::linalg::Turns;
using biyos::linalg::Window;
using biyos::test::drawn;
using biyos::test::Engine;
using biyos::test::Pivots;
using biyos::test::signed_draw;

constexpr Index kRows = 12;
constexpr Index kSummed = 8;
constexpr Real kRounding = 1e-12;

Block dominant()
{
    Engine engine(1);
    Block front = drawn(engine, {kRows, kRows}, 0);
    for (Index j = 0; j < kRows; ++j)
    {
        front.at(j, j) += signed_draw(engine, kRows + 1.0);
    }
    return front;
}

Window::Room room_for(Index rows)
{
    Window::Room room;
    room.prepare(rows);
    return room;
}

class RefusalTest : public testing::Test
{
  protected:
    RefusalTest() { refusals_.prepare(kRows); }

    Real entry(Index i, Index j) const { return i >= j ? front_.at(i, j) : front_.at(j, i); }

    Refusal refusal_of(Index column, Index witness) const
    {
        return {.column = column,
                .witness = witness,
                .diagonal = front_.at(column, column),
                .entry = entry(witness, column),
                .turn = window_.first(),
                .stands = true};
    }

    void refuse(Index column, Real diagonal, Real entry, Index turn, bool stands)
    {
        refusals_.add({.column = column,
                       .witness = kRows - 1,
                       .diagonal = diagonal,
                       .entry = entry,
                       .turn = turn,
                       .stands = stands});
    }

    void eliminate(Index size)
    {
        const Index k = window_.first();
        window_.bring(k);
        window_.bring(k + size - 1);
        Pivots pivots{.main = {front_.at(k, k)}, .below = {0.0}, .sizes = {size}};
        if (size == 2)
        {
            pivots.main.push_back(front_.at(k + 1, k + 1));
            pivots.below = {front_.at(k + 1, k), 0.0};
            front_.at(k + 1, k) = 0.0;
        }
        window_.eliminate(pivots.view());
    }

    void expect_followed()
    {
        const std::span<const Refusal> followed = refusals_.follow(window_);
        window_.flush();
        for (const Refusal &refusal : followed)
        {
            const Index c = window_.place_of(refusal.column);
            const Index witness = window_.place_of(refusal.witness);
            EXPECT_TRUE(refusal.stands);
            EXPECT_NEAR(refusal.diagonal, entry(c, c), kRounding);
            EXPECT_NEAR(refusal.entry, entry(witness, c), kRounding);
        }
    }

    Block front_ = dominant();
    Window::Room room_ = room_for(kRows);
    Native kernel_;
    Window window_{kernel_, tile_of(front_), kSummed, room_};
    Refusals refusals_;
};

}

TEST_F(RefusalTest, Followed)
{
    refusals_.add(refusal_of(6, kRows - 1));
    refusals_.add(refusal_of(7, 5));
    refusals_.add(refusal_of(5, 7));
    window_.exchange(4, 6);
    for (const Index size : {1, 2, 2})
    {
        eliminate(size);
        expect_followed();
    }
    EXPECT_EQ(refusals_.follow(window_).size(), 2U);
}

TEST_F(RefusalTest, Skipped)
{
    refusals_.add(refusal_of(6, 7));
    window_.skip();
    const std::span<Refusal> followed = refusals_.follow(window_);
    ASSERT_EQ(followed.size(), 1U);
    EXPECT_EQ(followed[0].diagonal, front_.at(6, 6));
    EXPECT_EQ(followed[0].entry, front_.at(7, 6));
}

TEST_F(RefusalTest, Witness)
{
    const Refusal lost = refusal_of(6, 0);
    refusals_.add(lost);
    eliminate(1);
    const std::span<Refusal> followed = refusals_.follow(window_);
    ASSERT_EQ(followed.size(), 1U);
    EXPECT_EQ(followed[0].entry, lost.entry);
    EXPECT_NE(followed[0].diagonal, lost.diagonal);
}

TEST_F(RefusalTest, Lapsed)
{
    refuse(2, 9.0, 1.0, 0, true);
    refuse(3, 1.0, 2.0, 0, false);
    refuse(4, -3.0, 2.0, 0, false);
    refuse(5, 3.0, -2.0, 0, false);
    Refusal *first = refusals_.lapsed();
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(first->column, 4);
    first->stands = true;
    EXPECT_EQ(refusals_.lapsed()->column, 5);
    refusals_.clear();
    EXPECT_EQ(refusals_.lapsed(), nullptr);
}

TEST_F(RefusalTest, Oldest)
{
    refuse(2, 1.0, 1.0, 3, true);
    refuse(3, 1.0, 1.0, 1, true);
    refuse(4, 1.0, 1.0, Turns::kNone, true);
    refuse(5, 1.0, 1.0, 1, true);
    for (const Index column : {4, 3, 5})
    {
        Refusal *refusal = refusals_.oldest(3);
        ASSERT_NE(refusal, nullptr);
        EXPECT_EQ(refusal->column, column);
        refusal->turn = 3;
    }
    EXPECT_EQ(refusals_.oldest(3), nullptr);
}
