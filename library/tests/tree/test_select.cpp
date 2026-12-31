#include "failure.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "tree/bricks.hpp"
#include "tree/select/best.hpp"
#include "tree/select/dive.hpp"
#include "tree/select/select.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <vector>

namespace
{

using biyos::Env;
using biyos::identical;
using biyos::Index;
using biyos::Lookup;
using biyos::Option;
using biyos::Real;
using biyos::to_size;
using biyos::test::failure;
using biyos::tree::Best;
using biyos::tree::Dive;
using biyos::tree::Entry;
using biyos::tree::NodeSelector;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr std::array kBounds{-kInfinity, -1.0, 0.0, 0.5, 2.0};
constexpr Index kMostDepth = 4;
constexpr Index kMostParent = 2;
constexpr Real kFound = 1.0;
constexpr int kSteps = 4000;

bool sorted_before(const Entry &a, const Entry &b)
{
    if (!identical(a.bound, b.bound))
    {
        return a.bound < b.bound;
    }
    if (a.depth != b.depth)
    {
        return a.depth > b.depth;
    }
    return a.id < b.id;
}

class Drive
{
  public:
    explicit Drive(std::uint64_t seed) : engine_(seed) {}

    void step()
    {
        if (open_.empty() || draw(3) != 0)
        {
            open_one();
        }
        else if (draw(2) == 0)
        {
            close_at(0);
        }
        else
        {
            close_at(draw(open_.size()));
        }
        check();
    }

    std::vector<std::uint64_t> drained()
    {
        std::vector<std::uint64_t> ids;
        while (const std::optional<Index> slot = best_.next(kInfinity))
        {
            const auto found = std::ranges::find(open_, *slot, &Entry::slot);
            EXPECT_NE(found, open_.end());
            ids.push_back(found->id);
            close_at(static_cast<std::size_t>(found - open_.begin()));
        }
        return ids;
    }

    std::vector<std::uint64_t> expected() const
    {
        std::vector<Entry> sorted = open_;
        std::ranges::sort(sorted, sorted_before);
        std::vector<std::uint64_t> ids;
        for (const Entry &entry : sorted)
        {
            ids.push_back(entry.id);
        }
        return ids;
    }

  private:
    std::size_t draw(std::size_t count)
    {
        return std::uniform_int_distribution<std::size_t>(0, count - 1)(engine_);
    }

    void open_one()
    {
        const Index slot = free_.empty() ? next_slot_++ : take_free();
        const Entry entry{
            .id = next_id_++,
            .parent = static_cast<Index>(draw(kMostParent + 1)),
            .depth = static_cast<Index>(draw(kMostDepth + 1)),
            .bound = kBounds[draw(kBounds.size())],
            .estimate = 0.0,
            .slot = slot,
        };
        best_.open(entry);
        dive_.open(entry);
        open_.push_back(entry);
    }

    Index take_free()
    {
        const std::size_t at = draw(free_.size());
        const Index slot = free_[at];
        free_.erase(free_.begin() + static_cast<std::ptrdiff_t>(at));
        return slot;
    }

    void close_at(std::size_t at)
    {
        const Entry entry = open_[at];
        best_.close(entry);
        dive_.close(entry);
        open_.erase(open_.begin() + static_cast<std::ptrdiff_t>(at));
        free_.push_back(entry.slot);
    }

    void check() const
    {
        if (open_.empty())
        {
            EXPECT_EQ(best_.next(kInfinity), std::nullopt);
            EXPECT_EQ(dive_.next(kInfinity), std::nullopt);
            return;
        }
        const Entry least = *std::ranges::min_element(open_, sorted_before);
        EXPECT_EQ(best_.next(kInfinity), least.slot);
        EXPECT_EQ(dive_.next(kFound), least.slot);
    }

    std::mt19937_64 engine_;
    Best best_;
    Dive dive_{std::make_unique<Best>()};
    std::vector<Entry> open_;
    std::vector<Index> free_;
    std::uint64_t next_id_ = 0;
    Index next_slot_ = 0;
};

Entry entry_of(std::uint64_t id, Index depth, Real bound, Index slot)
{
    return {
        .id = id,
        .parent = -1,
        .depth = depth,
        .bound = bound,
        .estimate = 0.0,
        .slot = slot,
    };
}

std::unique_ptr<Env> tree_env()
{
    auto env = std::make_unique<Env>();
    biyos::tree::add_bricks(env->registry());
    return env;
}

}

TEST(SelectorTest, SeededOrder)
{
    Drive drive(5);
    for (int step = 0; step < kSteps; ++step)
    {
        drive.step();
    }
    const std::vector<std::uint64_t> expected = drive.expected();
    EXPECT_FALSE(expected.empty());
    EXPECT_EQ(drive.drained(), expected);
}

TEST(SelectorTest, Ties)
{
    const std::array<Entry, 5> entries{
        entry_of(4, 1, 1.0, 0),
        entry_of(2, 3, 1.0, 1),
        entry_of(1, 3, 1.0, 2),
        entry_of(9, 0, -0.0, 3),
        entry_of(8, 7, 0.0, 4),
    };
    Best best;
    for (const Entry &entry : entries)
    {
        best.open(entry);
    }
    std::vector<Index> order;
    while (const std::optional<Index> slot = best.next(kInfinity))
    {
        order.push_back(*slot);
        best.close(entries[to_size(*slot)]);
    }
    EXPECT_EQ(order, (std::vector<Index>{3, 4, 2, 1, 0}));
}

TEST(SelectorTest, Refused)
{
    Best best;
    EXPECT_EQ(best.next(kInfinity), std::nullopt);
    best.open(entry_of(0, 0, 1.0, 2));
    EXPECT_EQ(failure([&] { best.open(entry_of(1, 0, 1.0, 2)); }),
              "internal error: best selector: slot 2 is already open");
    EXPECT_EQ(failure([&] { best.open(entry_of(1, 0, 1.0, -1)); }),
              "internal error: best selector: slot -1 is negative");
    EXPECT_EQ(failure([&] { best.close(entry_of(0, 0, 1.0, 1)); }),
              "internal error: best selector: slot 1 is not open");
    EXPECT_EQ(failure([&] { best.close(entry_of(0, 0, 1.0, 3)); }),
              "internal error: best selector: slot 3 is not open");
    best.close(entry_of(0, 0, 1.0, 2));
    EXPECT_EQ(failure([&] { best.close(entry_of(0, 0, 1.0, 2)); }),
              "internal error: best selector: slot 2 is not open");
}

TEST(SelectorTest, StaleRefused)
{
    Best best;
    const Entry stale = entry_of(0, 3, 1.0, 2);
    best.open(stale);
    best.close(stale);
    best.open(entry_of(5, 3, 1.0, 2));
    EXPECT_EQ(failure([&] { best.close(stale); }),
              "internal error: best selector: slot 2 holds node 5, not 0");
    EXPECT_EQ(best.next(kInfinity), 2);
}

TEST(SelectorTest, Choice)
{
    const auto env = tree_env();
    const auto chosen = env->registry().select<NodeSelector>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Best *>(chosen.get()), nullptr);
    env->options().set_string(Option::NodeSelect, "dive");
    const auto diving = env->registry().select<NodeSelector>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Dive *>(diving.get()), nullptr);
    env->options().set_string(Option::NodeSelect, "depth");
    const Lookup lookup(env->options());
    EXPECT_EQ(failure([&] { env->registry().select<NodeSelector>(lookup); }),
              "invalid argument: option 'nodesel': 'depth' is not one of best, dive");
}
