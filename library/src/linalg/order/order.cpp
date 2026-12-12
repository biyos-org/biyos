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

Permutation Ordering::order(const Pattern &graph, const Hints &hints, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "order");
    check_signs(graph.size(), hints.signs);
    check_pairs(graph.size(), hints.pairs);
    std::vector<Index> order(to_size(graph.size()));
    fill(graph, hints, order);
    return Permutation(std::move(order));
}

}
