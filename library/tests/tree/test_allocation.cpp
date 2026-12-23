#include "allocations.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/clock.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/interrupt.hpp"
#include "core/timing/timer.hpp"
#include "explorers.hpp"
#include "picture.hpp"
#include "solver/bricks.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/select/best.hpp"
#include "tree/select/select.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <limits>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Deadline;
using biyos::Env;
using biyos::Error;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::FakeClock;
using biyos::Index;
using biyos::Interrupt;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::test::allocated_bytes;
using biyos::test::allocations;
using biyos::test::Halving;
using biyos::test::PendingFailure;
using biyos::test::picture;
using biyos::tree::Best;
using biyos::tree::Box;
using biyos::tree::Change;
using biyos::tree::Child;
using biyos::tree::Entry;
using biyos::tree::Search;
using biyos::tree::Side;
using biyos::tree::Store;

constexpr Real kInf = std::numeric_limits<Real>::infinity();
constexpr std::array<Real, 4> kLower{0.0, -kInf, -5.0, 0.0};
constexpr std::array<Real, 4> kUpper{kInf, kInf, kInf, kInf};
constexpr std::size_t kAttempts = 100;
constexpr std::size_t kLongest = 1024;
constexpr std::size_t kHeld = 2;
constexpr Index kHeldSlot = 2;
constexpr std::size_t kTwins = 8;
constexpr Index kDepth = 6;
constexpr int kRounds = 6;
constexpr Index kSlots = 64;
constexpr Index kShallow = 4;
constexpr Index kDeep = 8;

std::vector<Change> rising(Real value, std::size_t length)
{
    std::vector<Change> changes;
    for (std::size_t k = 0; k < length; ++k)
    {
        changes.push_back({
            .column = to_index(k % kLower.size()),
            .side = Side::Lower,
            .value = value,
        });
    }
    return changes;
}

template <typename Action> bool exhausted(std::size_t successes, Action action)
{
    const PendingFailure failure(successes);
    try
    {
        action();
    }
    catch (const std::bad_alloc &)
    {
        return true;
    }
    return false;
}

template <typename Subject> std::size_t failures(Subject (*prepare)(), void (*action)(Subject &))
{
    Subject wanted = prepare();
    action(wanted);
    for (std::size_t successes = 0; successes < kAttempts; ++successes)
    {
        Subject subject = prepare();
        const std::string before = picture(subject);
        if (!exhausted(successes, [&] { action(subject); }))
        {
            EXPECT_EQ(picture(subject), picture(wanted));
            return successes;
        }
        EXPECT_EQ(picture(subject), before) << "after " << successes << " allocations";
        action(subject);
        EXPECT_EQ(picture(subject), picture(wanted));
    }
    return kAttempts;
}

Box fresh_box()
{
    return Box(kLower, kUpper);
}

void tighten(Box &box)
{
    static const std::vector<Change> changes = rising(1.0, 6);
    box.apply(changes);
}

void loosen(Box &box)
{
    constexpr std::array<Change, 2> kChanges{{
        {.column = 0, .side = Side::Lower, .value = 2.0},
        {.column = 0, .side = Side::Lower, .value = 1.0},
    }};
    try
    {
        box.apply(kChanges);
    }
    catch (const Error &)
    {
        return;
    }
    ADD_FAILURE() << "a loosening list was applied";
}

Store empty_store()
{
    return Store(fresh_box());
}

void add_root(Store &store)
{
    store.root(-1.0, -2.0, 0.0);
}

Store rooted()
{
    Store store = empty_store();
    add_root(store);
    return store;
}

void add_children(Store &store)
{
    static const std::vector<Change> changes = rising(1.0, 9);
    const std::span<const Change> all(changes);
    const std::array<Child, 3> children{{
        {.changes = all.first(1), .bound = 1.0, .proven = 0.5, .estimate = 1.0},
        {.changes = all.first(9), .bound = 2.0, .proven = 0.5, .estimate = 2.0},
        {.changes = all.first(4), .bound = 3.0, .proven = 0.5, .estimate = 3.0},
    }};
    store.add(store.current(), children);
}

Store split()
{
    Store store = rooted();
    add_children(store);
    return store;
}

Store descended()
{
    Store store = split();
    store.move(1);
    return store;
}

void move_down(Store &store)
{
    store.move(1);
}

void move_across(Store &store)
{
    store.move(2);
}

void close_child(Store &store)
{
    store.close(2);
}

Store thinned()
{
    Store store = split();
    close_child(store);
    return store;
}

void add_twins(Store &store)
{
    static const std::vector<Change> changes = rising(1.0, 9);
    const Child child{.changes = changes, .bound = 1.0, .proven = 0.5, .estimate = 1.0};
    const std::array<Child, 2> children{child, child};
    store.add(store.current(), children);
}

bool failed_alias(std::size_t successes)
{
    Store store = split();
    const std::span<const Change> held = store.changes(kHeldSlot);
    const Child child{.changes = held, .bound = 1.0, .proven = 0.5, .estimate = 1.0};
    const std::vector<Child> children(kTwins, child);
    if (!exhausted(successes, [&] { store.add(store.current(), children); }))
    {
        return false;
    }
    EXPECT_EQ(store.changes(kHeldSlot).data(), held.data())
        << "after " << successes << " allocations";
    return true;
}

std::size_t spent(Store &store, Index root)
{
    const std::size_t start = allocations();
    std::array<Index, kDepth + 1> path{};
    path[0] = root;
    constexpr std::array<Change, 2> kChanges{{
        {.column = 1, .side = Side::Lower, .value = 1.0},
        {.column = 1, .side = Side::Upper, .value = 2.0},
    }};
    const std::span<const Change> all(kChanges);
    for (std::size_t depth = 1; depth < path.size(); ++depth)
    {
        const std::array<Child, 2> children{{
            {.changes = all.last(depth % 3), .bound = 0.0, .proven = 0.5, .estimate = 0.0},
            {.changes = all.last(1), .bound = 0.0, .proven = 0.5, .estimate = 0.0},
        }};
        const std::span<const Index> added = store.add(path[depth - 1], children);
        path[depth] = added[1];
        store.close(added[0]);
        store.move(path[depth]);
    }
    for (std::size_t depth = path.size() - 1; depth > 0; --depth)
    {
        store.close(path[depth]);
    }
    store.move(root);
    return allocations() - start;
}

Entry entry_at(Index slot)
{
    return {
        .id = to_size(slot),
        .depth = slot % kDepth,
        .bound = 1.0,
        .estimate = 0.0,
        .slot = slot,
    };
}

std::size_t spent(Best &best)
{
    const std::size_t start = allocations();
    for (Index slot = 0; slot < kSlots; ++slot)
    {
        best.open(entry_at(slot));
    }
    while (const std::optional<Index> slot = best.next())
    {
        best.close(entry_at(*slot));
    }
    return allocations() - start;
}

void ignore(const Event &) {}

std::size_t nodes_of(Index depth)
{
    return (std::size_t{2} << depth) - 1;
}

std::size_t searched(Env &env, Index depth)
{
    FakeClock clock;
    Interrupt interrupt;
    const Lookup lookup(env.options());
    const Deadline deadline(lookup, clock, interrupt);
    const std::vector<Real> lower(to_size(depth), 0.0);
    const std::vector<Real> upper(to_size(depth), 4.0);
    Search search(env.registry(), lookup, Box(lower, upper));
    Halving explorer(depth, 1.0);
    TimingTree tree;
    const std::size_t start = allocations();
    search.run(explorer, deadline, Timing{env.stream(), tree});
    return allocations() - start;
}

}

TEST(AllocationTest, BoxApply)
{
    EXPECT_GT(failures(fresh_box, tighten), 0U);
    EXPECT_GT(failures(fresh_box, loosen), 0U);
}

TEST(AllocationTest, StoreRoot)
{
    EXPECT_GT(failures(empty_store, add_root), 0U);
}

TEST(AllocationTest, StoreAdd)
{
    EXPECT_GT(failures(rooted, add_children), 0U);
    EXPECT_GT(failures(thinned, add_twins), 0U);
}

TEST(AllocationTest, StoreAliases)
{
    std::size_t successes = 0;
    while (successes < kAttempts && failed_alias(successes))
    {
        ++successes;
    }
    EXPECT_GT(successes, 0U);
    EXPECT_LT(successes, kAttempts);
}

TEST(AllocationTest, StoreMove)
{
    EXPECT_GT(failures(split, move_down), 0U);
    EXPECT_GT(failures(descended, move_across), 0U);
}

TEST(AllocationTest, StoreClose)
{
    EXPECT_EQ(failures(split, close_child), 0U);
}

TEST(AllocationTest, SteadyStore)
{
    Store store(fresh_box());
    const Index root = store.root(0.0, 0.0, 0.0);
    EXPECT_GT(spent(store, root), 0U);
    for (int round = 0; round < kRounds; ++round)
    {
        EXPECT_EQ(spent(store, root), 0U);
    }
}

TEST(AllocationTest, SteadySelector)
{
    Best best;
    EXPECT_GT(spent(best), 0U);
    for (int round = 0; round < kRounds; ++round)
    {
        EXPECT_EQ(spent(best), 0U);
    }
}

TEST(AllocationTest, DriftingLengths)
{
    Store store(fresh_box());
    const Index root = store.root(0.0, 0.0, 0.0);
    const std::vector<Change> changes = rising(1.0, kLongest);
    std::array<Index, kHeld> held{};
    const std::size_t start = allocated_bytes();
    for (std::size_t length = 1; length <= kLongest; ++length)
    {
        const Child child{
            .changes = std::span(changes).first(length),
            .bound = 0.0,
            .proven = 0.0,
            .estimate = 0.0,
        };
        Index &slot = held[length % kHeld];
        if (length > kHeld)
        {
            store.close(slot);
        }
        slot = store.add(root, std::span(&child, 1))[0];
    }
    constexpr std::size_t kClasses = std::bit_width(kLongest);
    constexpr std::size_t kLive = kHeld * kLongest;
    EXPECT_LT(allocated_bytes() - start, 8 * kClasses * kLive * sizeof(Change));
}

TEST(AllocationTest, NodeEvents)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    const std::size_t quiet = searched(env, kShallow);
    const std::size_t growth = searched(env, kDeep) - quiet;
    EXPECT_LT(growth, nodes_of(kDeep) - nodes_of(kShallow));
    env.events().add_hook(EventKind::Message, EventLevel::Debug, ignore);
    EXPECT_EQ(searched(env, kShallow), quiet);
    env.events().add_hook(EventKind::Node, EventLevel::Info, ignore);
    EXPECT_GT(searched(env, kShallow), quiet);
}
