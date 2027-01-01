#include "linalg/front/window.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "draws.hpp"
#include "linalg/dense/interchange.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/step.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"
#include "tiles/tiles.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::identical;
using biyos::Index;
using biyos::Real;
using biyos::to_size;
using biyos::linalg::apply_pivot;
using biyos::linalg::Block;
using biyos::linalg::interchange;
using biyos::linalg::Native;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::linalg::Window;
using biyos::test::below;
using biyos::test::drawn;
using biyos::test::Engine;
using biyos::test::failure;
using biyos::test::Pivots;
using biyos::test::signed_draw;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kRounding = 1e-12;
constexpr std::uint64_t kSeeds = 8;
constexpr Index kTotal = 100;

struct Size
{
    Index rows;
    Index summed;
};

enum class Move
{
    Bring,
    Exchange,
    One,
    Two,
    Skip,
    Flush,
};

struct Weight
{
    Move move;
    Index share;
};

constexpr Weight kWeights[] = {
    {Move::Bring, 40},
    {Move::Exchange, 15},
    {Move::One, 25},
    {Move::Two, 15},
    {Move::Skip, 3},
    {Move::Flush, 2},
};
constexpr Size kSizes[] = {{5, 5}, {6, 3}, {40, 25}, {90, 70}, {120, 120}};
constexpr Size kLong{70, 50};
constexpr Index kPast = 8;

Block dominant(Engine &engine, Index n)
{
    Block front = drawn(engine, {n, n}, 0);
    for (Index j = 0; j < n; ++j)
    {
        front.at(j, j) += signed_draw(engine, n + 1.0);
    }
    return front;
}

std::vector<Index> identity(Index n)
{
    std::vector<Index> items(to_size(n));
    std::iota(items.begin(), items.end(), Index{0});
    return items;
}

Pivots pivot_of(Block &front, Index k, Index size)
{
    Pivots pivots{.main = {front.at(k, k)}, .below = {0.0}, .sizes = {size}};
    if (size == 2)
    {
        pivots.main.push_back(front.at(k + 1, k + 1));
        pivots.below = {front.at(k + 1, k), 0.0};
        front.at(k + 1, k) = 0.0;
    }
    return pivots;
}

struct Eager
{
    Block front;
    std::vector<Index> permutation;
    Index first = 0;

    void exchange(Index i, Index j)
    {
        interchange(tile_of(front), i, j);
        std::swap(permutation[to_size(i)], permutation[to_size(j)]);
    }

    void eliminate(Index size)
    {
        Native kernel;
        Block copies(front.rows(), size);
        const Pivots pivots = pivot_of(front, first, size);
        apply_pivot(kernel, tile_of(front), first, pivots.view(), tile_of(copies));
        first += size;
    }

    void skip()
    {
        for (Index i = first; i < front.rows(); ++i)
        {
            front.at(i, first) = 0.0;
        }
        ++first;
    }
};

Window::Room blank(Index rows)
{
    Window::Room room;
    room.prepare(rows);
    std::ranges::fill(room.panel, kNan);
    return room;
}

class Compared
{
  public:
    Compared(const Block &front, Index summed)
        : eager_{.front = front, .permutation = identity(summed)}, front_(front), summed_(summed),
          room_(blank(front.rows())), window_(kernel_, tile_of(front_), summed, room_)
    {
    }

    Window &window() { return window_; }
    Block &front() { return front_; }
    const Block &eager() const { return eager_.front; }
    bool done() const { return window_.first() == summed_; }
    Index held() const { return window_.current() - window_.first(); }

    bool idle() const
    {
        return std::ranges::all_of(room_.panel, [](Real value) { return std::isnan(value); });
    }

    void bring(Index c)
    {
        const Index want = c < window_.current() ? c : window_.end();
        const Index to = window_.bring(c);
        EXPECT_EQ(to, want);
        eager_.exchange(to, c);
    }

    void exchange(Index i, Index j)
    {
        window_.exchange(i, j);
        eager_.exchange(i, j);
    }

    void eliminate(Index size)
    {
        window_.eliminate(pivot_of(front_, window_.first(), size).view());
        eager_.eliminate(size);
    }

    void skip()
    {
        window_.skip();
        eager_.skip();
    }

    void expect_current() const { expect_columns(window_.first(), window_.current()); }

    void expect_whole()
    {
        window_.close();
        expect_columns(0, front_.columns());
    }

  private:
    void expect_columns(Index from, Index to) const
    {
        ASSERT_TRUE(std::ranges::equal(std::span(room_.permutation).first(to_size(summed_)),
                                       eager_.permutation));
        ASSERT_EQ(window_.first(), eager_.first);
        const Real allowed = kRounding * front_.rows();
        for (Index j = from; j < to; ++j)
        {
            for (Index i = j; i < front_.rows(); ++i)
            {
                ASSERT_NEAR(front_.at(i, j), eager_.front.at(i, j), allowed) << i << ", " << j;
            }
        }
    }

    Eager eager_;
    Block front_;
    Index summed_;
    Window::Room room_;
    Native kernel_;
    Window window_;
};

template <typename Action> std::string misuse(Action action)
{
    return failure(action, ErrorKind::Internal);
}

Move drawn_move(Engine &engine, Index held)
{
    if (held == 0)
    {
        return Move::Bring;
    }
    Index left = below(engine, kTotal);
    for (const Weight &weight : kWeights)
    {
        left -= weight.share;
        if (left < 0)
        {
            return weight.move;
        }
    }
    return Move::Flush;
}

void apply(Compared &pair, Engine &engine, Index summed)
{
    const Index first = pair.window().first();
    const Index held = pair.held();
    switch (drawn_move(engine, held))
    {
    case Move::Bring:
        pair.bring(first + below(engine, summed - first));
        return;
    case Move::Exchange:
        pair.exchange(first + below(engine, held), first + below(engine, held));
        return;
    case Move::One:
        pair.eliminate(1);
        return;
    case Move::Two:
        pair.eliminate((std::min)(held, 2));
        return;
    case Move::Skip:
        pair.skip();
        return;
    case Move::Flush:
        pair.window().flush();
        return;
    }
}

}

TEST(WindowTest, Moves)
{
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        for (const Size &size : kSizes)
        {
            SCOPED_TRACE(seed);
            Engine engine(seed);
            Compared pair(dominant(engine, size.rows), size.summed);
            while (!pair.done())
            {
                apply(pair, engine, size.summed);
                pair.expect_current();
                ASSERT_FALSE(HasFatalFailure());
            }
            pair.expect_whole();
            ASSERT_FALSE(HasFatalFailure());
        }
    }
}

TEST(WindowTest, Pair)
{
    Engine engine(1);
    Compared pair(dominant(engine, kLong.rows), kLong.summed);
    for (Index k = 0; k < Window::kPending - 1; ++k)
    {
        pair.bring(kLong.summed - 1);
        pair.eliminate(1);
    }
    pair.bring(Window::kPending + 1);
    pair.bring(Window::kPending + 1);
    pair.eliminate(2);
    pair.expect_whole();
}

TEST(WindowTest, Skip)
{
    Engine engine(2);
    Compared pair(dominant(engine, kLong.rows), kLong.summed);
    pair.bring(3);
    pair.skip();
    pair.bring(2);
    pair.eliminate(1);
    pair.bring(4);
    pair.expect_current();
    pair.expect_whole();
}

TEST(WindowTest, Zeros)
{
    Engine engine(6);
    Compared pair(dominant(engine, kLong.rows), kLong.summed);
    for (Index k = 0; k < Window::kPending + kPast; ++k)
    {
        pair.bring(k);
        pair.skip();
    }
    EXPECT_TRUE(pair.idle());
    EXPECT_EQ(pair.window().end(), pair.window().first());
    pair.bring(kLong.summed - 1);
    pair.eliminate(1);
    pair.bring(kLong.summed - 1);
    pair.expect_current();
    pair.expect_whole();
}

TEST(WindowTest, Late)
{
    Engine engine(3);
    const Block front = dominant(engine, kLong.rows);
    Compared pair(front, kLong.summed);
    pair.bring(0);
    pair.eliminate(1);
    EXPECT_EQ(pair.window().end(), 1);
    EXPECT_EQ(pair.front().at(2, 1), front.at(2, 1));
    pair.bring(1);
    EXPECT_NE(pair.front().at(2, 1), front.at(2, 1));
    EXPECT_EQ(pair.front().at(3, 2), front.at(3, 2));
    pair.expect_current();
}

TEST(WindowTest, Returned)
{
    Engine engine(4);
    Compared pair(dominant(engine, kLong.rows), kLong.summed);
    pair.eliminate(1);
    for (Index c = 1; c < 1 + kPast; ++c)
    {
        pair.bring(c);
    }
    EXPECT_EQ(pair.window().end(), 1 + kPast);
    pair.window().flush();
    EXPECT_EQ(pair.window().end(), 1);
    EXPECT_EQ(pair.window().current(), kLong.summed);
    pair.expect_current();
    EXPECT_EQ(pair.window().bring(kLong.summed - 1), kLong.summed - 1);
}

TEST(WindowTest, Opened)
{
    Engine engine(7);
    Compared pair(dominant(engine, kLong.rows), kLong.summed);
    for (Index k = 0; k < kLong.summed; ++k)
    {
        if (k == pair.window().end())
        {
            pair.window().open(Window::kPending);
            EXPECT_EQ(pair.window().end(), (std::min)(k + Window::kPending, kLong.summed));
        }
        pair.eliminate(1);
        pair.expect_current();
    }
    pair.expect_whole();
}

TEST(WindowTest, Places)
{
    Engine engine(8);
    Compared pair(dominant(engine, kLong.rows), kLong.summed);
    const Window &window = pair.window();
    pair.bring(0);
    pair.eliminate(1);
    pair.bring(7);
    pair.bring(9);
    pair.exchange(1, 2);
    EXPECT_EQ(window.column_at(1), 9);
    for (Index c = 0; c < kLong.rows; ++c)
    {
        EXPECT_EQ(window.place_of(window.column_at(c)), c);
    }
    EXPECT_EQ(window.place_of(kLong.summed), kLong.summed);
}

TEST(WindowTest, Change)
{
    Engine engine(9);
    Compared pair(dominant(engine, kLong.rows), kLong.summed);
    for (const Index size : {1, 2})
    {
        pair.bring(kLong.summed - 1);
        pair.bring(kLong.summed - 2);
        const Block before = pair.eager();
        pair.eliminate(size);
        const Window::Change change = pair.window().change();
        for (Index j = pair.window().first(); j < kLong.summed; ++j)
        {
            const Real want = before.at(kLong.rows - 1, j) - pair.eager().at(kLong.rows - 1, j);
            EXPECT_NEAR(change.at(kLong.rows - 1, j), want, kRounding * kLong.rows);
        }
    }
    pair.bring(kLong.summed - 1);
    pair.skip();
    EXPECT_EQ(pair.window().change().left.columns(), 0);
}

TEST(WindowTest, Abandoned)
{
    Engine engine(9);
    Native kernel;
    Window::Room room = blank(kLong.rows);
    Block left = dominant(engine, kLong.rows);
    Window open(kernel, tile_of(left), kLong.summed, room);
    open.eliminate(pivot_of(left, 0, 1).view());
    open.flush();
    open.eliminate(pivot_of(left, 1, 1).view());
    open.bring(kPast);
    const Block whole = dominant(engine, kLong.rows);
    Block front = whole;
    Window(kernel, tile_of(front), kLong.summed, room).close();
    EXPECT_TRUE(std::ranges::equal(front.values(), whole.values(), identical));
}

TEST(WindowTest, Refused)
{
    Engine engine(5);
    Compared pair(dominant(engine, kLong.rows), kLong.summed);
    const Pivots two{.main = {1.0, 1.0}, .below = {0.0, 0.0}, .sizes = {2}};
    Window &window = pair.window();
    pair.eliminate(1);
    pair.bring(1);
    EXPECT_EQ(misuse([&] { window.bring(0); }),
              "internal error: front window: column 0 is outside 1 to 50");
    EXPECT_EQ(misuse([&] { window.bring(50); }),
              "internal error: front window: column 50 is outside 1 to 50");
    EXPECT_EQ(misuse([&] { window.exchange(1, 2); }),
              "internal error: front window: column 2 is outside 1 to 2");
    EXPECT_EQ(misuse([&] { window.exchange(2, 1); }),
              "internal error: front window: column 2 is outside 1 to 2");
    EXPECT_EQ(misuse([&] { window.eliminate(two.view()); }),
              "internal error: front window: column 2 is outside 1 to 2");
    pair.eliminate(1);
    EXPECT_EQ(misuse([&] { window.skip(); }),
              "internal error: front window: column 2 is outside 2 to 2");
}
