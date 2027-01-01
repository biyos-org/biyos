#include "linalg/symbolic/analyse.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"
#include "linalg/symbolic/columns/counts.hpp"
#include "linalg/symbolic/columns/etree.hpp"
#include "linalg/symbolic/flops.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/fronts.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/sources.hpp"
#include "linalg/symbolic/stack.hpp"
#include "linalg/symbolic/statistics.hpp"
#include "linalg/symbolic/supernodes.hpp"

#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

struct Ordered
{
    Permutation permutation;
    std::vector<Index> parent;
};

[[noreturn]] void refuse(const std::string &object, const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, object, reason);
}

void check(const Pattern &pattern, const Permutation &permutation, const Settings &settings)
{
    if (permutation.size() != pattern.size())
    {
        refuse("permutation",
               "size " + text_of(permutation.size()) + " for size " + text_of(pattern.size()));
    }
    const Costs &costs = settings.costs;
    for (const Offset cost : {costs.front, costs.block, costs.addition, costs.fill, costs.solve})
    {
        if (cost < 0)
        {
            refuse("cost", text_of(cost) + " is below 0");
        }
    }
    if (!std::isfinite(settings.slack) || settings.slack < 0.0)
    {
        refuse("slack", text_of(settings.slack) + " is not a finite nonnegative ratio");
    }
}

std::vector<Index> gathered(std::span<const Index> values, std::span<const Index> order)
{
    std::vector<Index> moved(order.size());
    for (std::size_t k = 0; k < order.size(); ++k)
    {
        moved[k] = values[to_size(order[k])];
    }
    return moved;
}

Ordered postordered(const Pattern &pattern, const Permutation &permutation)
{
    const std::vector<Index> parent = elimination_tree(Adjacency(pattern, permutation.inverse()));
    const Permutation order(postorder(Children(parent)));
    return {.permutation = Permutation(gathered(permutation.order(), order.order())),
            .parent = relabelled(parent, order)};
}

Assembly assembled(const Ordered &ordered, const Counts &counts, const Costs &costs)
{
    const Supernodes supernodes = fundamental(ordered.parent, counts.columns);
    return assembly_of(supernodes, merged(supernodes, counts, costs));
}

Counts counts_in(const Counts &counts, std::span<const Index> order)
{
    return {.rows = gathered(counts.rows, order), .columns = gathered(counts.columns, order)};
}

}

Tree analyse(const Pattern &pattern,
             const Permutation &permutation,
             const Settings &settings,
             Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "analyse");
    check(pattern, permutation, settings);
    const Ordered ordered = postordered(pattern, permutation);
    const Adjacency graph(pattern, ordered.permutation.inverse());
    const Counts counts = counts_of(graph, ordered.parent);
    Assembly assembly = assembled(ordered, counts, settings.costs);
    const Permutation order(std::move(assembly.order));
    Fronts fronts(assembly.nodes, graph, order);
    Sources sources = postpone(assembly.nodes, fronts);
    std::vector<Offset> flops = flops_of(assembly.nodes, sources);
    const Statistics statistics =
        statistics_of(assembly.nodes, counts.columns, stack_of(assembly.nodes));
    return {.permutation = Permutation(gathered(ordered.permutation.order(), order.order())),
            .parent = relabelled(ordered.parent, order),
            .counts = counts_in(counts, order.order()),
            .nodes = std::move(assembly.nodes),
            .fronts = std::move(fronts),
            .sources = std::move(sources),
            .flops = std::move(flops),
            .statistics = statistics,
            .costs = settings.costs,
            .slack = settings.slack};
}

Work work_of(const Pattern &pattern, const Permutation &permutation, const Settings &settings)
{
    check(pattern, permutation, settings);
    const Ordered ordered = postordered(pattern, permutation);
    const Adjacency graph(pattern, ordered.permutation.inverse());
    const Counts counts = counts_of(graph, ordered.parent);
    return work_of(assembled(ordered, counts, settings.costs).nodes);
}

}
