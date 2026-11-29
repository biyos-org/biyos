#include "linalg/order/order.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/partner.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg
{

Permutation Ordering::order(const Pattern &graph, std::span<const Index> pairs, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "order");
    check_pairs(graph.size(), pairs);
    std::vector<Index> order(to_size(graph.size()));
    fill(graph, order);
    return Permutation(std::move(order));
}

}
