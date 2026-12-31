#include "tree/select/best.hpp"

#include "core/env/error.hpp"
#include "core/memory/room.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/text/text.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace biyos::tree
{

namespace
{

constexpr std::string_view kObject = "best selector";
constexpr Index kAbsent = -1;
constexpr Index kBeyond = -1;

Error misplaced(Index slot, const std::string &reason)
{
    return Error(ErrorKind::Internal, std::string(kObject), "slot " + text_of(slot) + " " + reason);
}

}

void Best::start(Depths depths)
{
    choices_ = depths.choices;
}

void Best::open(const Entry &entry)
{
    if (entry.slot < 0)
    {
        throw misplaced(entry.slot, "is negative");
    }
    const std::size_t slot = to_size(entry.slot);
    if (slot >= positions_.size())
    {
        make_room(positions_, slot + 1);
        positions_.resize(slot + 1, kAbsent);
    }
    if (positions_[slot] != kAbsent)
    {
        throw misplaced(entry.slot, "is already open");
    }
    make_room(heap_, heap_.size() + 1);
    heap_.push_back(entry);
    rise(heap_.size() - 1);
}

void Best::close(const Entry &entry)
{
    const std::size_t at = position_of(entry);
    positions_[to_size(entry.slot)] = kAbsent;
    const Entry last = heap_.back();
    heap_.pop_back();
    if (at == heap_.size())
    {
        return;
    }
    place(at, last);
    rise(at);
    sink(at);
}

std::optional<Index> Best::next(Real) const
{
    if (heap_.empty())
    {
        return std::nullopt;
    }
    return heap_.front().slot;
}

Index Best::rank_of(const Entry &entry) const noexcept
{
    return entry.depth <= choices_ ? entry.depth : kBeyond;
}

bool Best::before(const Entry &a, const Entry &b) const noexcept
{
    if (!identical(a.bound, b.bound))
    {
        return precedes(a.bound, b.bound);
    }
    const Index first = rank_of(a);
    const Index second = rank_of(b);
    if (first != second)
    {
        return first > second;
    }
    return a.id < b.id;
}

std::size_t Best::position_of(const Entry &entry) const
{
    const Index slot = entry.slot;
    if (slot < 0 || to_size(slot) >= positions_.size() || positions_[to_size(slot)] == kAbsent)
    {
        throw misplaced(slot, "is not open");
    }
    const std::size_t at = to_size(positions_[to_size(slot)]);
    if (heap_[at].id != entry.id)
    {
        throw misplaced(slot, "holds node " + text_of(heap_[at].id) + ", not " + text_of(entry.id));
    }
    return at;
}

void Best::place(std::size_t at, const Entry &entry)
{
    heap_[at] = entry;
    positions_[to_size(entry.slot)] = to_index(at);
}

void Best::rise(std::size_t at)
{
    const Entry entry = heap_[at];
    while (at > 0)
    {
        const std::size_t parent = (at - 1) / 2;
        if (!before(entry, heap_[parent]))
        {
            break;
        }
        place(at, heap_[parent]);
        at = parent;
    }
    place(at, entry);
}

void Best::sink(std::size_t at)
{
    const Entry entry = heap_[at];
    for (std::size_t child = 2 * at + 1; child < heap_.size(); child = 2 * at + 1)
    {
        if (child + 1 < heap_.size() && before(heap_[child + 1], heap_[child]))
        {
            ++child;
        }
        if (!before(heap_[child], entry))
        {
            break;
        }
        place(at, heap_[child]);
        at = child;
    }
    place(at, entry);
}

}
