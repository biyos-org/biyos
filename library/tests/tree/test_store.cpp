#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "failure.hpp"
#include "picture.hpp"
#include "tree/domain.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <span>
#include <string>
#include <vector>

using biyos::identical;
using biyos::Index;
using biyos::Real;
using biyos::to_size;
using biyos::test::failure;
using biyos::test::picture;
using biyos::tree::Box;
using biyos::tree::Change;
using biyos::tree::Child;
using biyos::tree::Node;
using biyos::tree::Side;
using biyos::tree::State;
using biyos::tree::Store;

namespace
{

constexpr Real kInf = std::numeric_limits<Real>::infinity();
constexpr std::array<Real, 4> kLower{0.0, -kInf, -1000.0, 0.0};
constexpr std::array<Real, 4> kUpper{1000.0, kInf, 1000.0, 1.0};
constexpr std::size_t kNodes = 3000;
constexpr std::size_t kMostChildren = 3;
constexpr std::size_t kMostChanges = 9;
constexpr std::size_t kFamily = 40;
constexpr std::size_t kListed = 5;
constexpr Real kNaN = std::numeric_limits<Real>::quiet_NaN();
constexpr std::array<Change, 1> kLowerOne{{{.column = 0, .side = Side::Lower, .value = 1.0}}};

struct Record
{
    std::uint64_t parent;
    std::vector<Change> changes;
};

struct Trace
{
    std::vector<std::uint64_t> ids;
    std::vector<Real> bounds;
};

Real drawn(std::mt19937_64 &engine)
{
    return static_cast<Real>(engine() % 2001) - 1000.0;
}

Change tightening(std::mt19937_64 &engine, const Box &box)
{
    const auto column = static_cast<Index>(engine() % kLower.size());
    const Real lower = box.lower()[to_size(column)];
    const Real upper = box.upper()[to_size(column)];
    const Real value = drawn(engine);
    if (engine() % 2 == 0)
    {
        return {.column = column,
                .side = Side::Lower,
                .value = (std::max)(lower, (std::min)(upper, value))};
    }
    return {.column = column,
            .side = Side::Upper,
            .value = (std::min)(upper, (std::max)(lower, value))};
}

std::vector<Change> drawn_changes(std::mt19937_64 &engine, const Box &box)
{
    Box drawing = box;
    std::vector<Change> changes;
    const std::size_t count = 1 + engine() % kMostChanges;
    for (std::size_t k = 0; k < count; ++k)
    {
        changes.push_back(tightening(engine, drawing));
        drawing.apply(std::span(changes).last(1));
    }
    return changes;
}

bool replayed(const Store &store, const std::vector<Record> &records)
{
    std::vector<Real> lower(kLower.begin(), kLower.end());
    std::vector<Real> upper(kUpper.begin(), kUpper.end());
    std::vector<std::uint64_t> chain;
    for (std::uint64_t id = store.node(store.current()).id; id != 0; id = records[id].parent)
    {
        chain.push_back(id);
    }
    for (auto id = chain.rbegin(); id != chain.rend(); ++id)
    {
        for (const Change &change : records[*id].changes)
        {
            std::vector<Real> &side = change.side == Side::Lower ? lower : upper;
            side[to_size(change.column)] = change.value;
        }
    }
    return std::ranges::equal(store.box().lower(), lower, identical) &&
           std::ranges::equal(store.box().upper(), upper, identical);
}

class Drive
{
  public:
    explicit Drive(std::uint64_t seed) : engine_(seed), store_(Box(kLower, kUpper)) {}

    Trace run(std::size_t nodes)
    {
        open_.push_back(store_.root(0.0, 0.0, 0.0));
        records_.push_back({.parent = 0, .changes = {}});
        while (!open_.empty())
        {
            const std::size_t pick = engine_() % open_.size();
            const Index slot = open_[pick];
            open_[pick] = open_.back();
            open_.pop_back();
            visit(slot);
            if (records_.size() < nodes)
            {
                split();
            }
            store_.close(slot);
        }
        EXPECT_GE(records_.size(), nodes);
        EXPECT_LT(to_size(high_), records_.size());
        return trace_;
    }

  private:
    void visit(Index slot)
    {
        store_.move(slot);
        EXPECT_EQ(store_.current(), slot);
        EXPECT_TRUE(replayed(store_, records_));
        trace_.ids.push_back(store_.node(slot).id);
        trace_.bounds.insert(trace_.bounds.end(),
                             store_.box().lower().begin(),
                             store_.box().lower().end());
        trace_.bounds.insert(trace_.bounds.end(),
                             store_.box().upper().begin(),
                             store_.box().upper().end());
    }

    void split()
    {
        const std::size_t least = open_.empty() ? 1 : 0;
        const std::size_t count = least + engine_() % (kMostChildren + 1 - least);
        std::vector<std::vector<Change>> lists;
        for (std::size_t k = 0; k < count; ++k)
        {
            lists.push_back(drawn_changes(engine_, store_.box()));
        }
        std::vector<Child> children;
        for (const std::vector<Change> &changes : lists)
        {
            children.push_back({.changes = changes,
                                .bound = drawn(engine_),
                                .proven = drawn(engine_),
                                .estimate = 0.0});
        }
        const Node parent = store_.node(store_.current());
        const std::uint64_t first = records_.size();
        const std::size_t spare = free_slots();
        std::size_t fresh = 0;
        std::size_t k = 0;
        for (const Index slot : store_.add(store_.current(), children))
        {
            const Node &node = store_.node(slot);
            EXPECT_EQ(node.id, first + k);
            EXPECT_EQ(node.depth, parent.depth + 1);
            EXPECT_EQ(node.bound, children[k].bound);
            EXPECT_EQ(node.proven, children[k].proven);
            records_.push_back({.parent = parent.id, .changes = lists[k]});
            open_.push_back(slot);
            if (slot >= high_)
            {
                ++fresh;
            }
            high_ = (std::max)(high_, slot + 1);
            ++k;
        }
        EXPECT_EQ(fresh, count - (std::min)(count, spare));
    }

    std::size_t free_slots() const
    {
        std::size_t count = 0;
        for (Index slot = 0; slot < high_; ++slot)
        {
            if (store_.node(slot).state == State::Free)
            {
                ++count;
            }
        }
        return count;
    }

    std::mt19937_64 engine_;
    Store store_;
    std::vector<Record> records_;
    std::vector<Index> open_;
    Index high_ = 1;
    Trace trace_;
};

Child child_of(std::span<const Change> changes)
{
    return {.changes = changes, .bound = 0.0, .proven = 0.0, .estimate = 0.0};
}

Index added(Store &store, std::span<const Change> changes)
{
    const Child child = child_of(changes);
    return store.add(store.current(), std::span(&child, 1))[0];
}

Store rooted()
{
    Store store(Box(kLower, kUpper));
    store.root(0.0, 0.0, 0.0);
    return store;
}

}

TEST(StoreTest, SlotSize)
{
    EXPECT_LE(sizeof(Node), 56U);
    EXPECT_LE(sizeof(Change), 16U);
}

TEST(StoreTest, RandomTree)
{
    Drive(7).run(kNodes);
}

TEST(StoreTest, SameSeed)
{
    const Trace first = Drive(11).run(kNodes);
    const Trace second = Drive(11).run(kNodes);
    EXPECT_EQ(first.ids, second.ids);
    EXPECT_TRUE(std::ranges::equal(first.bounds, second.bounds, identical));
}

TEST(StoreTest, ClosedRefused)
{
    Store store = rooted();
    const Index root = store.current();
    const Index child = added(store, kLowerOne);
    store.close(root);
    EXPECT_EQ(store.node(root).state, State::Closed);
    EXPECT_THROW(store.move(root), biyos::Error);
    EXPECT_THROW(store.root(0.0, 0.0, 0.0), biyos::Error);
    store.close(child);
    EXPECT_EQ(store.node(root).state, State::Free);
    EXPECT_THROW(store.move(child), biyos::Error);
}

TEST(StoreTest, MoveRefused)
{
    Store store = rooted();
    const Index child = added(store, kLowerOne);
    const Index sibling = added(store, kLowerOne);
    store.move(child);
    store.close(sibling);
    const std::string before = picture(store);
    EXPECT_EQ(failure([&] { store.move(sibling); }),
              "internal error: tree store: slot 2 is not open");
    EXPECT_EQ(failure([&] { store.move(3); }), "internal error: tree store: slot 3 out of range");
    EXPECT_EQ(picture(store), before);
}

TEST(StoreTest, LooseningRefused)
{
    Store store = rooted();
    store.move(added(store, kLowerOne));
    constexpr std::array<Change, 1> kLoose{{{.column = 0, .side = Side::Lower, .value = 0.5}}};
    const std::array<Child, 2> children{child_of(kLowerOne), child_of(kLoose)};
    const std::string before = picture(store);
    EXPECT_EQ(failure([&] { store.add(store.current(), children); }),
              "internal error: tree box: lower bound of column 0 loosened to 0.5");
    EXPECT_EQ(picture(store), before);
}

TEST(StoreTest, ParentRefused)
{
    Store store = rooted();
    const Index root = store.current();
    store.move(added(store, kLowerOne));
    const Child child = child_of(kLowerOne);
    const std::string before = picture(store);
    EXPECT_EQ(failure([&] { store.add(root, std::span(&child, 1)); }),
              "internal error: tree store: slot 0 is not the current node");
    EXPECT_EQ(picture(store), before);
}

TEST(StoreTest, NaNRefused)
{
    Store store(Box(kLower, kUpper));
    const std::string message = "internal error: tree store: a node's bound is NaN";
    EXPECT_EQ(failure([&] { store.root(kNaN, 0.0, 0.0); }), message);
    EXPECT_EQ(failure([&] { store.root(0.0, kNaN, 0.0); }), message);
    const Index root = store.root(0.0, 0.0, 0.0);
    Child bound = child_of(kLowerOne);
    bound.bound = -kNaN;
    Child proven = child_of(kLowerOne);
    proven.proven = -kNaN;
    const std::string before = picture(store);
    for (const Child &refused : {bound, proven})
    {
        const std::array<Child, 2> children{child_of(kLowerOne), refused};
        EXPECT_EQ(failure([&] { store.add(root, children); }), message);
        EXPECT_EQ(picture(store), before);
    }
}

TEST(StoreTest, CurrentFreed)
{
    Store store = rooted();
    const Index root = store.current();
    const Index child = added(store, kLowerOne);
    store.move(child);
    store.close(child);
    EXPECT_EQ(store.current(), -1);
    EXPECT_THROW(added(store, kLowerOne), biyos::Error);
    store.move(root);
    EXPECT_EQ(store.current(), root);
    EXPECT_TRUE(std::ranges::equal(store.box().lower(), kLower, identical));
}

TEST(StoreTest, CurrentKept)
{
    Store store = rooted();
    const Index root = store.current();
    const Index child = added(store, kLowerOne);
    store.close(root);
    EXPECT_EQ(store.current(), root);
    store.close(child);
    EXPECT_EQ(store.current(), -1);
}

TEST(StoreTest, FreeRefused)
{
    Store store = rooted();
    const Index child = added(store, kLowerOne);
    store.close(child);
    EXPECT_EQ(failure([&] { store.changes(child); }), "internal error: tree store: slot 1 is free");
}

TEST(StoreTest, NeverVisited)
{
    Store store = rooted();
    const Index root = store.current();
    const Index child = added(store, kLowerOne);
    store.close(child);
    EXPECT_EQ(store.node(child).state, State::Free);
    EXPECT_EQ(store.node(root).live, 0);
    EXPECT_EQ(added(store, kLowerOne), child);
}

TEST(StoreTest, AnyOrder)
{
    Store store = rooted();
    std::vector<Index> slots{store.current()};
    for (std::size_t k = 0; k < kFamily; ++k)
    {
        store.move(slots[k / 2]);
        slots.push_back(added(store, kLowerOne));
    }
    std::ranges::shuffle(slots, std::mt19937_64(17));
    const auto open = [&](Index slot) { return store.node(slot).state == State::Open; };
    auto left = std::ssize(slots);
    for (const Index slot : slots)
    {
        store.close(slot);
        EXPECT_EQ(std::ranges::count_if(slots, open), --left);
    }
    const auto freed = [&](Index slot) { return store.node(slot).state == State::Free; };
    EXPECT_TRUE(std::ranges::all_of(slots, freed));
    EXPECT_EQ(store.current(), -1);
}

TEST(StoreTest, EmptyList)
{
    Store store = rooted();
    const Index first = added(store, {});
    const Index second = added(store, {});
    store.move(first);
    EXPECT_TRUE(store.changes(first).empty());
    EXPECT_TRUE(std::ranges::equal(store.box().upper(), kUpper, identical));
    store.close(first);
    store.move(second);
    EXPECT_EQ(store.current(), second);
}

TEST(StoreTest, SharedList)
{
    Store store = rooted();
    std::array<Change, kListed> changes{};
    for (std::size_t k = 0; k < kListed; ++k)
    {
        changes[k] = {.column = 0, .side = Side::Upper, .value = 900.0 - static_cast<Real>(k)};
    }
    Index slot = added(store, changes);
    for (std::size_t k = 0; k < kFamily; ++k)
    {
        const std::array<Child, 2> children{
            child_of(store.changes(slot)),
            child_of(store.changes(slot).first(1)),
        };
        slot = store.add(store.current(), children)[0];
        for (std::size_t at = 0; at < kListed; ++at)
        {
            const Change &change = store.changes(slot)[at];
            EXPECT_EQ(change.column, changes[at].column);
            EXPECT_EQ(change.side, changes[at].side);
            EXPECT_TRUE(identical(change.value, changes[at].value));
        }
    }
}
