#include "linalg/quotient/externals.hpp"

#include "core/numbers.hpp"
#include "linalg/quotient/estimates.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/quotient/groups.hpp"
#include "linalg/quotient/marks.hpp"

namespace biyos::linalg::quotient
{

namespace
{

Offset node_entries(const Graph &graph, Index pivot)
{
    Offset entries = 0;
    for (const Index node : graph.list(pivot))
    {
        entries += to_offset(graph.elements(node).size());
    }
    return entries;
}

Offset element_entries(const Graph &graph,
                       const Estimates &estimates,
                       const Marks &inside,
                       Index pivot,
                       Offset limit)
{
    Offset entries = 0;
    for (const Index node : graph.list(pivot))
    {
        if (!estimates.waits(node, pivot))
        {
            continue;
        }
        for (const Index element : graph.elements(node))
        {
            entries += counted(graph, inside, element) ? to_offset(graph.list(element).size()) : 0;
            if (entries >= limit)
            {
                return limit;
            }
        }
    }
    return entries;
}

Offset weight_outside(const Graph &graph, const Groups &groups, const Marks &inside, Index element)
{
    Offset total = 0;
    for (const Index node : graph.list(element))
    {
        total += inside.has(node) ? 0 : groups.weight(node);
    }
    return total;
}

}

Side cheaper(const Graph &graph, const Estimates &estimates, const Marks &inside, Index pivot)
{
    const Offset limit = node_entries(graph, pivot);
    return element_entries(graph, estimates, inside, pivot, limit) < limit ? Side::Elements
                                                                           : Side::Nodes;
}

void Externals::prepare(Index size)
{
    met_.prepare(size);
    outside_.assign(to_size(size), 0);
}

void Externals::renew() noexcept
{
    met_.renew();
}

Offset Externals::add(const Graph &graph,
                      const Groups &groups,
                      const Marks &inside,
                      Index node) noexcept
{
    Offset reads = 0;
    for (const Index element : graph.elements(node))
    {
        if (!counted(graph, inside, element) || met_.has(element))
        {
            continue;
        }
        met_.set(element);
        outside_[to_size(element)] = weight_outside(graph, groups, inside, element);
        reads += to_offset(graph.list(element).size());
    }
    return reads;
}

}
