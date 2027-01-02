#include "linalg/front/exchanges.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <cstddef>
#include <span>
#include <utility>

namespace biyos::linalg
{

void Exchanges::prepare(Index largest)
{
    waiting_.reserve(to_size(largest));
}

void Exchanges::start()
{
    waiting_.clear();
}

void Exchanges::defer(Tile<Real> front, Index i, Index j, Index columns)
{
    if (columns == 0)
    {
        return;
    }
    if (waiting_.size() == waiting_.capacity())
    {
        settle(front);
    }
    waiting_.push_back({.i = i, .j = j, .columns = columns});
}

void Exchanges::settle(Tile<Real> front)
{
    std::size_t next = 0;
    for (Index c = 0; next < waiting_.size(); ++c)
    {
        while (next < waiting_.size() && waiting_[next].columns <= c)
        {
            ++next;
        }
        const std::span<Real> column = front.column(c);
        for (const Exchange &exchange : std::span(waiting_).subspan(next))
        {
            std::swap(column[to_size(exchange.i)], column[to_size(exchange.j)]);
        }
    }
    waiting_.clear();
}

}
