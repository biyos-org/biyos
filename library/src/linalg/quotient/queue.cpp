#include "linalg/quotient/queue.hpp"

#include "core/numbers.hpp"

#include <limits>

namespace biyos::linalg::quotient
{

namespace
{

constexpr Index kAbsent = -1;
constexpr int kNodeBits = std::numeric_limits<Index>::digits + 1;

Offset packed(Index node, Index key)
{
    return (Offset{key} << kNodeBits) | node;
}

Index node_of(Offset entry)
{
    return static_cast<Index>(entry);
}

Index parent_of(Index slot)
{
    return (slot - 1) / 2;
}

}

void Queue::prepare(Index size)
{
    heap_.assign(to_size(size), 0);
    slot_.assign(to_size(size), kAbsent);
    count_ = 0;
}

bool Queue::empty() const noexcept
{
    return count_ == 0;
}

Index Queue::front() const noexcept
{
    return node_of(heap_[0]);
}

void Queue::push(Index node, Index key)
{
    ++count_;
    rise(count_ - 1, packed(node, key));
}

void Queue::move(Index node, Index key)
{
    sift(slot_[to_size(node)], packed(node, key));
}

void Queue::remove(Index node)
{
    const Index slot = slot_[to_size(node)];
    if (slot == kAbsent)
    {
        return;
    }
    slot_[to_size(node)] = kAbsent;
    --count_;
    if (slot < count_)
    {
        sift(slot, heap_[to_size(count_)]);
    }
}

Index Queue::pop()
{
    const Index top = front();
    remove(top);
    return top;
}

void Queue::sift(Index slot, Offset entry) noexcept
{
    if (slot > 0 && entry < heap_[to_size(parent_of(slot))])
    {
        rise(slot, entry);
    }
    else
    {
        sink(slot, entry);
    }
}

void Queue::put(Index slot, Offset entry) noexcept
{
    heap_[to_size(slot)] = entry;
    slot_[to_size(node_of(entry))] = slot;
}

void Queue::rise(Index slot, Offset entry) noexcept
{
    while (slot > 0 && entry < heap_[to_size(parent_of(slot))])
    {
        put(slot, heap_[to_size(parent_of(slot))]);
        slot = parent_of(slot);
    }
    put(slot, entry);
}

void Queue::sink(Index slot, Offset entry) noexcept
{
    while (slot < count_ / 2)
    {
        Index child = 2 * slot + 1;
        if (child < count_ - 1)
        {
            child += Index{heap_[to_size(child + 1)] < heap_[to_size(child)]};
        }
        if (entry < heap_[to_size(child)])
        {
            break;
        }
        put(slot, heap_[to_size(child)]);
        slot = child;
    }
    put(slot, entry);
}

}
