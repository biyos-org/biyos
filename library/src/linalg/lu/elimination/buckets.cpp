#include "linalg/lu/elimination/buckets.hpp"

#include "linalg/lu/elimination/active.hpp"

namespace biyos::linalg::lu
{

void Buckets::reset(Index items)
{
    heads_.assign(to_size(items) + 1, kNone);
    next_.assign(to_size(items), kNone);
    previous_.assign(to_size(items), kNone);
    counts_.assign(to_size(items), 0);
}

void Buckets::place(Index item, Index count) noexcept
{
    drop(item);
    if (count == 0)
    {
        return;
    }
    const Index first = heads_[to_size(count)];
    next_[to_size(item)] = first;
    previous_[to_size(item)] = kNone;
    if (first != kNone)
    {
        previous_[to_size(first)] = item;
    }
    heads_[to_size(count)] = item;
    counts_[to_size(item)] = count;
}

void Buckets::drop(Index item) noexcept
{
    const Index count = counts_[to_size(item)];
    if (count == 0)
    {
        return;
    }
    const Index after = next_[to_size(item)];
    const Index before = previous_[to_size(item)];
    if (after != kNone)
    {
        previous_[to_size(after)] = before;
    }
    if (before != kNone)
    {
        next_[to_size(before)] = after;
    }
    else
    {
        heads_[to_size(count)] = after;
    }
    counts_[to_size(item)] = 0;
}

Index Buckets::head(Index count) const noexcept
{
    return to_size(count) < heads_.size() ? heads_[to_size(count)] : kNone;
}

Index Buckets::next(Index item) const noexcept
{
    return next_[to_size(item)];
}

}
