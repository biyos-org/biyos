#include "linalg/order/matched.hpp"

#include "core/numbers.hpp"
#include "linalg/matching/compressed.hpp"
#include "linalg/matching/pairing.hpp"
#include "linalg/order/order.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

Ordering::Capabilities Matched::capabilities() const noexcept
{
    return {.adjacent = true, .locked = false};
}

void Matched::prepare(Index, Offset) {}

void Matched::fill(const Pattern &graph, const Hints &hints, std::span<Index> order)
{
    const Nodes nodes = nodes_of(pairs_of(graph, hints), hints.signs);
    const Pattern reduced = compressed(graph, nodes);
    std::vector<Index> sequence(to_size(reduced.size()));
    elimination_.prepare(reduced.size(), reduced.entries());
    elimination_.run(reduced, sequence);
    expand(nodes, sequence, order);
}

}
