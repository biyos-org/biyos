#include "relax/envelopes/chain.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/unary.hpp"
#include "expr/forms/factors.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"

#include <cstddef>
#include <span>
#include <unordered_map>
#include <vector>

namespace biyos::relax
{

namespace
{

constexpr Real kUnit = 1.0;

std::vector<Link> links_of(Index factors)
{
    std::vector<Link> links;
    for (Index next = 1; next < factors; ++next)
    {
        const Index previous = next == 1 ? 0 : factors + next - 2;
        links.push_back({.left = previous, .right = next});
    }
    return links;
}

Interval box_of(Factor factor, Interval node) noexcept
{
    if (factor.times == 1)
    {
        return node;
    }
    const Interval exponent = Interval::point(static_cast<Real>(factor.times));
    return image_of(Operator::ConstantPower, exponent, node);
}

}

Chain chain_of(const Graph &graph, Offset product)
{
    Chain chain;
    std::unordered_map<Offset, std::size_t> places;
    const auto scale = [&chain](Real constant)
    {
        if (!identical(constant, kUnit))
        {
            chain.constants.push_back(constant);
        }
    };
    const auto take = [&chain, &places](Offset node)
    {
        const auto [entry, fresh] = places.try_emplace(node, chain.factors.size());
        if (fresh)
        {
            chain.factors.push_back({.node = node, .times = 0});
        }
        ++chain.factors[entry->second].times;
    };
    visit_factors(graph, product, scale, take);
    chain.links = links_of(to_index(chain.factors.size()));
    return chain;
}

void enclose(const Chain &chain,
             std::span<const Interval> nodes,
             std::span<Interval> operands) noexcept
{
    std::size_t filled = 0;
    for (const Factor factor : chain.factors)
    {
        operands[filled++] = box_of(factor, nodes[to_size(factor.node)]);
    }
    for (const Link link : chain.links)
    {
        operands[filled++] = operands[to_size(link.left)] * operands[to_size(link.right)];
    }
}

}
