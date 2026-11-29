#include "linalg/quotient/queue.hpp"

#include "core/numbers.hpp"

namespace biyos::linalg::quotient
{

namespace
{

constexpr Index kAbsent = -1;

Index parent_of(Index slot)
{
    return (slot - 1) / 2;
}

}

void Queue::prepare(Index size)
{
    heap_.assign(to_size(size), 0);
    slot_.assign(to_size(size), kAbsent);
    key_.assign(to_size(size), 0);
    count_ = 0;
}

bool Queue::empty() const noexcept
{
    return count_ == 0;
}

void Queue::push(Index node, Index key)
{
    key_[to_size(node)] = key;
    put(count_, node);
    ++count_;
    rise(count_ - 1);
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
    if (slot == count_)
    {
        return;
    }
    const Index moved = heap_[to_size(count_)];
    put(slot, moved);
    rise(slot);
    sink(slot);
}

Index Queue::pop()
{
    const Index top = heap_[0];
    remove(top);
    return top;
}

bool Queue::before(Index a, Index b) const noexcept
{
    const Index left = key_[to_size(a)];
    const Index right = key_[to_size(b)];
    return left < right || (left == right && a < b);
}

void Queue::put(Index slot, Index node) noexcept
{
    heap_[to_size(slot)] = node;
    slot_[to_size(node)] = slot;
}

void Queue::rise(Index slot) noexcept
{
    const Index node = heap_[to_size(slot)];
    while (slot > 0 && before(node, heap_[to_size(parent_of(slot))]))
    {
        put(slot, heap_[to_size(parent_of(slot))]);
        slot = parent_of(slot);
    }
    put(slot, node);
}

void Queue::sink(Index slot) noexcept
{
    const Index node = heap_[to_size(slot)];
    while (slot < count_ / 2)
    {
        Index child = 2 * slot + 1;
        if (child < count_ - 1 && before(heap_[to_size(child + 1)], heap_[to_size(child)]))
        {
            ++child;
        }
        if (!before(heap_[to_size(child)], node))
        {
            break;
        }
        put(slot, heap_[to_size(child)]);
        slot = child;
    }
    put(slot, node);
}

}
