#include "linalg/symbolic/columns/adjacency.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

std::vector<Offset> degrees_of(const Pattern &pattern, std::span<const Index> inverse)
{
    std::vector<Offset> starts(to_size(pattern.size()) + 1, 0);
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (const Index i : pattern.column(j))
        {
            if (i != j)
            {
                ++starts[to_size(inverse[to_size(i)]) + 1];
                ++starts[to_size(inverse[to_size(j)]) + 1];
            }
        }
    }
    for (std::size_t k = 1; k < starts.size(); ++k)
    {
        starts[k] += starts[k - 1];
    }
    return starts;
}

}

Adjacency::Adjacency(const Pattern &pattern, std::span<const Index> inverse)
    : starts_(degrees_of(pattern, inverse)), neighbours_(to_size(starts_.back()))
{
    std::vector<Offset> next(starts_.begin(), starts_.end() - 1);
    for (Index j = 0; j < pattern.size(); ++j)
    {
        const Index b = inverse[to_size(j)];
        for (const Index i : pattern.column(j))
        {
            if (i != j)
            {
                const Index a = inverse[to_size(i)];
                neighbours_[to_size(next[to_size(a)]++)] = b;
                neighbours_[to_size(next[to_size(b)]++)] = a;
            }
        }
    }
}

Index Adjacency::size() const noexcept
{
    return to_index(starts_.size() - 1);
}

std::span<const Index> Adjacency::neighbours(Index node) const noexcept
{
    return slice(std::span<const Index>(neighbours_), starts_, to_size(node));
}

}
