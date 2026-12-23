#include "tree/store.hpp"

#include "core/env/error.hpp"
#include "core/memory/room.hpp"
#include "core/text/text.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace biyos::tree
{

namespace
{

constexpr std::string_view kObject = "tree store";
constexpr std::size_t kMostEntries = (std::numeric_limits<Index>::max)();

Error internal(const std::string &message)
{
    return Error(ErrorKind::Internal, std::string(kObject), message);
}

Error misused(Index slot, const std::string &reason)
{
    return internal("slot " + text_of(slot) + " " + reason);
}

Error full(std::string_view what)
{
    return Error(ErrorKind::NoMemory, std::string(kObject), "too many " + std::string(what));
}

void check_bounds(const Child &child)
{
    if (std::isnan(child.bound) || std::isnan(child.proven))
    {
        throw internal("a node's bound is NaN");
    }
}

std::size_t class_of(std::size_t length) noexcept
{
    return static_cast<std::size_t>(std::bit_width(length - 1));
}

std::size_t capacity_of(std::size_t size_class) noexcept
{
    return std::size_t{1} << size_class;
}

template <typename T>
void claim_room(std::vector<T> &items, std::size_t extra, std::string_view what)
{
    if (extra > kMostEntries - items.size())
    {
        throw full(what);
    }
    reserve_more(items, extra);
}

}

Store::Store(Box box) : box_(std::move(box)) {}

Index Store::root(Real bound, Real proven, Real estimate)
{
    if (next_id_ != 0)
    {
        throw internal("root added twice");
    }
    const Child child{.changes = {}, .bound = bound, .proven = proven, .estimate = estimate};
    check_bounds(child);
    reserve(std::span(&child, 1));
    make_room(path_, 1);
    current_ = insert(-1, child);
    path_.push_back({.id = nodes_[to_size(current_)].id, .count = 0});
    return current_;
}

std::span<const Index> Store::add(Index parent, std::span<const Child> children)
{
    check_open(parent);
    if (parent != current_)
    {
        throw misused(parent, "is not the current node");
    }
    for (const Child &child : children)
    {
        check_bounds(child);
        box_.check(child.changes);
    }
    stage(children);
    reserve(children);
    added_.clear();
    auto rest = std::span<const Change>(staged_);
    for (Child child : children)
    {
        child.changes = rest.first(child.changes.size());
        rest = rest.subspan(child.changes.size());
        added_.push_back(insert(parent, child));
    }
    return added_;
}

void Store::close(Index slot)
{
    check_open(slot);
    nodes_[to_size(slot)].state = State::Closed;
    Index at = slot;
    while (at >= 0 && nodes_[to_size(at)].state == State::Closed && nodes_[to_size(at)].live == 0)
    {
        const Index parent = nodes_[to_size(at)].parent;
        free_slot(at);
        if (parent >= 0)
        {
            --nodes_[to_size(parent)].live;
        }
        at = parent;
    }
}

void Store::move(Index slot)
{
    check_open(slot);
    const Index depth = shared_depth(slot);
    reserve_descent(slot);
    climb(depth);
    descend();
    current_ = slot;
}

const Node &Store::node(Index slot) const
{
    if (slot < 0 || to_size(slot) >= nodes_.size())
    {
        throw misused(slot, "out of range");
    }
    return nodes_[to_size(slot)];
}

std::span<const Change> Store::changes(Index slot) const
{
    const Node &held = node(slot);
    if (held.state == State::Free)
    {
        throw misused(slot, "is free");
    }
    return std::span<const Change>(arena_).subspan(to_size(held.start), to_size(held.count));
}

const Box &Store::box() const noexcept
{
    return box_;
}

Index Store::current() const noexcept
{
    return current_;
}

Index Store::FreeList::take(Index next) noexcept
{
    --size;
    return std::exchange(first, next);
}

Index Store::FreeList::put(Index at) noexcept
{
    ++size;
    return std::exchange(first, at);
}

void Store::check_open(Index slot) const
{
    if (node(slot).state != State::Open)
    {
        throw misused(slot, "is not open");
    }
}

void Store::stage(std::span<const Child> children)
{
    staged_.clear();
    for (const Child &child : children)
    {
        reserve_more(staged_, child.changes.size());
        staged_.insert(staged_.end(), child.changes.begin(), child.changes.end());
    }
}

std::size_t Store::fresh_changes(std::span<const Child> children) const
{
    std::array<Index, kClasses> wanted{};
    std::size_t fresh = 0;
    for (const Child &child : children)
    {
        const std::size_t length = child.changes.size();
        if (length > kMostEntries)
        {
            throw full("changes in one node");
        }
        if (length == 0)
        {
            continue;
        }
        const std::size_t size_class = class_of(length);
        if (++wanted[size_class] > spare_.ranges[size_class].size)
        {
            fresh += capacity_of(size_class);
        }
    }
    return fresh;
}

void Store::reserve(std::span<const Child> children)
{
    const std::size_t reused = (std::min)(children.size(), to_size(spare_.slots.size));
    claim_room(nodes_, children.size() - reused, "nodes");
    make_room(added_, children.size());
    claim_room(arena_, fresh_changes(children), "changes");
}

Index Store::insert(Index parent, const Child &child)
{
    const Index depth = parent < 0 ? 0 : nodes_[to_size(parent)].depth + 1;
    const Index slot = take_slot();
    const Index start = take_range(child.changes.size());
    std::ranges::copy(child.changes, arena_.begin() + start);
    nodes_[to_size(slot)] = {
        .id = next_id_++,
        .bound = child.bound,
        .proven = child.proven,
        .estimate = child.estimate,
        .parent = parent,
        .depth = depth,
        .start = start,
        .count = to_index(child.changes.size()),
        .live = 0,
        .state = State::Open,
    };
    if (parent >= 0)
    {
        ++nodes_[to_size(parent)].live;
    }
    return slot;
}

Index Store::take_slot()
{
    if (spare_.slots.size == 0)
    {
        nodes_.push_back({});
        return to_index(nodes_.size() - 1);
    }
    return spare_.slots.take(nodes_[to_size(spare_.slots.first)].parent);
}

Index Store::take_range(std::size_t length)
{
    if (length == 0)
    {
        return 0;
    }
    FreeList &spare = spare_.ranges[class_of(length)];
    if (spare.size == 0)
    {
        const Index start = to_index(arena_.size());
        arena_.resize(arena_.size() + capacity_of(class_of(length)));
        return start;
    }
    return spare.take(arena_[to_size(spare.first)].column);
}

void Store::free_slot(Index slot)
{
    Node &freed = nodes_[to_size(slot)];
    if (freed.count > 0)
    {
        FreeList &spare = spare_.ranges[class_of(to_size(freed.count))];
        arena_[to_size(freed.start)].column = spare.put(freed.start);
    }
    freed.state = State::Free;
    freed.parent = spare_.slots.put(slot);
    if (slot == current_)
    {
        current_ = -1;
    }
}

Index Store::shared_depth(Index slot)
{
    chain_.clear();
    Index at = slot;
    while (true)
    {
        const Node &held = nodes_[to_size(at)];
        const std::size_t depth = to_size(held.depth);
        if (depth < path_.size() && path_[depth].id == held.id)
        {
            return held.depth;
        }
        reserve_more(chain_, 1);
        chain_.push_back(at);
        at = held.parent;
    }
}

void Store::reserve_descent(Index slot)
{
    std::size_t changes = 0;
    for (const Index at : chain_)
    {
        changes += to_size(nodes_[to_size(at)].count);
    }
    box_.reserve(changes);
    make_room(path_, to_size(nodes_[to_size(slot)].depth) + 1);
}

void Store::climb(Index depth)
{
    while (path_.size() > to_size(depth) + 1)
    {
        box_.undo(path_.back().count);
        path_.pop_back();
    }
}

void Store::descend()
{
    for (auto at = chain_.rbegin(); at != chain_.rend(); ++at)
    {
        const Node &held = nodes_[to_size(*at)];
        box_.apply(changes(*at));
        path_.push_back({.id = held.id, .count = held.count});
    }
}

}
