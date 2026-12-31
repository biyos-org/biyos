#include "linalg/matching/pairing.hpp"

#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/order/order.hpp"
#include "linalg/sparse/partner.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <span>
#include <vector>

namespace biyos::linalg
{

namespace
{

using symbolic::Adjacency;

bool lighter(const Adjacency &adjacency, Index candidate, Index best)
{
    return best == kAlone ||
           adjacency.neighbours(candidate).size() < adjacency.neighbours(best).size();
}

void match(const Adjacency &adjacency,
           std::span<const std::int8_t> signs,
           std::span<Index> pairs,
           Index row)
{
    Index best = kAlone;
    for (const Index k : adjacency.neighbours(row))
    {
        if (signs[to_size(k)] > 0 && pairs[to_size(k)] == kAlone && lighter(adjacency, k, best))
        {
            best = k;
        }
    }
    if (best != kAlone)
    {
        pairs[to_size(row)] = best;
        pairs[to_size(best)] = row;
    }
}

bool linked(const Pattern &graph, Index i, Index j)
{
    const auto [low, high] = std::minmax(i, j);
    return std::ranges::binary_search(graph.column(low), high);
}

}

std::vector<Index> matching_of(const Pattern &graph, std::span<const std::int8_t> signs)
{
    std::vector<Index> pairs(to_size(graph.size()), kAlone);
    if (signs.empty())
    {
        return pairs;
    }
    std::vector<Index> identity(to_size(graph.size()));
    std::iota(identity.begin(), identity.end(), Index{0});
    const Adjacency adjacency(graph, identity);
    for (Index row = 0; row < graph.size(); ++row)
    {
        if (signs[to_size(row)] < 0)
        {
            match(adjacency, signs, pairs, row);
        }
    }
    return pairs;
}

void check_adjacent(const Pattern &graph, std::span<const Index> pairs)
{
    for (Index i = 0; i < to_index(pairs.size()); ++i)
    {
        const Index partner = pairs[to_size(i)];
        if (partner != kAlone && !linked(graph, i, partner))
        {
            refuse("pair of " + text_of(i), "partner " + text_of(partner) + " is not a neighbour");
        }
    }
}

std::vector<Index> pairs_of(const Pattern &graph, const Ordering::Hints &hints)
{
    if (hints.pairs.empty())
    {
        return matching_of(graph, hints.signs);
    }
    check_adjacent(graph, hints.pairs);
    return {hints.pairs.begin(), hints.pairs.end()};
}

}
