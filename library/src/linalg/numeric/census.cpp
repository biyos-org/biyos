#include "linalg/numeric/census.hpp"

#include "core/numbers.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/statistics.hpp"

#include <cstddef>

namespace biyos::linalg::numeric
{

void Census::reserve(Index size, Index nodes)
{
    nodes_.assign(to_size(nodes), symbolic::Node{});
    counts_.assign(to_size(size), 0);
}

symbolic::Statistics Census::take(const symbolic::Tree &tree, const Store &store, Offset stack)
{
    for (std::size_t s = 0; s < nodes_.size(); ++s)
    {
        const Panel &panel = store.panel(to_index(s));
        nodes_[s] = {.start = panel.position,
                     .stop = panel.position + panel.count,
                     .front = panel.front,
                     .parent = tree.nodes[s].parent};
        for (Index k = 0; k < panel.count; ++k)
        {
            counts_[to_size(panel.position + k)] = panel.front - k;
        }
    }
    return symbolic::statistics_of(nodes_, counts_, stack, tree.statistics.depth);
}

}
