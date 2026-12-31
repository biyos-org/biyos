#include "linalg/front/turns.hpp"

#include "core/numbers.hpp"

#include <algorithm>
#include <span>

namespace biyos::linalg
{

void Turns::prepare(Index largest)
{
    turns_.assign(to_size(largest), 0);
}

void Turns::start(Index summed)
{
    std::fill_n(turns_.begin(), summed, kUntried);
    bound_ = 0;
}

void Turns::refuse(Index column, Index first)
{
    turns_[to_size(column)] = first;
}

Index Turns::next(std::span<const Index> permutation, Index first, Index end)
{
    for (Index c = first; c < end; ++c)
    {
        const Index turn = turns_[to_size(permutation[to_size(c)])];
        if (turn != kUntried && turn < first)
        {
            return c;
        }
    }
    return untried(permutation, first);
}

Index Turns::untried(std::span<const Index> permutation, Index first)
{
    const Index summed = to_index(permutation.size());
    Index best = kNone;
    Index least = summed;
    for (Index c = first; c < summed && least > bound_; ++c)
    {
        const Index column = permutation[to_size(c)];
        if (column < least && turns_[to_size(column)] == kUntried)
        {
            best = c;
            least = column;
        }
    }
    bound_ = least + 1;
    return best;
}

}
