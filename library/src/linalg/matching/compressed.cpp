#include "linalg/matching/compressed.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/partner.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg
{

namespace
{

int sign_of(std::span<const std::int8_t> signs, Index i)
{
    return signs.empty() ? 1 : signs[to_size(i)];
}

void join(Nodes &nodes, std::span<const std::int8_t> signs, Index row, Index partner)
{
    const Index node = to_index(nodes.lead.size());
    nodes.of[to_size(row)] = node;
    if (partner == kAlone)
    {
        nodes.lead.push_back(row);
        nodes.follow.push_back(kAlone);
        return;
    }
    nodes.of[to_size(partner)] = node;
    const bool swapped = sign_of(signs, partner) > sign_of(signs, row);
    nodes.lead.push_back(swapped ? partner : row);
    nodes.follow.push_back(swapped ? row : partner);
}

}

Nodes nodes_of(std::span<const Index> pairs, std::span<const std::int8_t> signs)
{
    Nodes nodes{.of = std::vector<Index>(pairs.size(), kAlone), .lead = {}, .follow = {}};
    for (Index row = 0; row < to_index(pairs.size()); ++row)
    {
        if (nodes.of[to_size(row)] == kAlone)
        {
            join(nodes, signs, row, pairs[to_size(row)]);
        }
    }
    return nodes;
}

Pattern compressed(const Pattern &graph, const Nodes &nodes)
{
    std::vector<std::pair<Index, Index>> links;
    links.reserve(to_size(graph.entries()));
    for (Index j = 0; j < graph.size(); ++j)
    {
        for (const Index i : graph.column(j))
        {
            links.push_back(std::minmax(nodes.of[to_size(i)], nodes.of[to_size(j)]));
        }
    }
    std::ranges::sort(links);
    const auto repeated = std::ranges::unique(links);
    links.erase(repeated.begin(), repeated.end());
    const Index size = to_index(nodes.lead.size());
    std::vector<Offset> starts(to_size(size) + 1, 0);
    std::vector<Index> rows;
    rows.reserve(links.size());
    for (const auto &[column, row] : links)
    {
        ++starts[to_size(column) + 1];
        rows.push_back(row);
    }
    for (std::size_t k = 1; k < starts.size(); ++k)
    {
        starts[k] += starts[k - 1];
    }
    return {size, std::move(starts), std::move(rows)};
}

void expand(const Nodes &nodes, std::span<const Index> order, std::span<Index> rows)
{
    std::size_t next = 0;
    for (const Index node : order)
    {
        rows[next++] = nodes.lead[to_size(node)];
        if (nodes.follow[to_size(node)] != kAlone)
        {
            rows[next++] = nodes.follow[to_size(node)];
        }
    }
}

}
