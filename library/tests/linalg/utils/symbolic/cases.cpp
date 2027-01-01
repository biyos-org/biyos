#include "symbolic/cases.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "draws.hpp"
#include "graphs.hpp"
#include "linalg/order/amd.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"
#include "linalg/symbolic/columns/etree.hpp"
#include "linalg/symbolic/forest.hpp"
#include "systems.hpp"

#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Pattern;
using linalg::Permutation;
using linalg::symbolic::Adjacency;
using linalg::symbolic::Children;
using linalg::symbolic::elimination_tree;
using linalg::symbolic::postorder;

constexpr Sizes kSmall{.primal = 18, .dual = 8, .links = 3};
constexpr Index kChains = 4;
constexpr Index kChain = 6;

struct Named
{
    std::string name;
    Pattern pattern;
};

Pattern forest()
{
    std::vector<Link> links;
    for (Index c = 0; c < kChains; ++c)
    {
        for (Index k = 1; k < kChain; ++k)
        {
            links.push_back({.row = c * kChain + k, .column = c * kChain + k - 1});
        }
    }
    return linked(kChains * kChain + 2, links);
}

Pattern full(Index size)
{
    std::vector<Link> links;
    for (Index j = 0; j < size; ++j)
    {
        for (Index i = j + 1; i < size; ++i)
        {
            links.push_back({.row = i, .column = j});
        }
    }
    return linked(size, links);
}

std::vector<Named> patterns()
{
    std::vector<Named> named;
    named.push_back({"empty", Pattern(0, {0}, {})});
    named.push_back({"single", arrow(1)});
    named.push_back({"diagonal", linked(7, {})});
    named.push_back({"arrow", arrow(9)});
    named.push_back({"full", full(6)});
    named.push_back({"forest", forest()});
    named.push_back({"grid", grid(6)});
    named.push_back({"square", grid(9)});
    for (std::size_t seed = 1; seed <= 8; ++seed)
    {
        const Index size = 10 + to_index(seed) * 7;
        named.push_back({"scattered " + std::to_string(seed),
                         scattered(seed, size, size * to_index(seed % 3 + 1))});
    }
    for (std::uint64_t seed = 1; seed <= 3; ++seed)
    {
        named.push_back({"quasidefinite " + std::to_string(seed),
                         quasidefinite(seed, kSmall).matrix.pattern()});
        named.push_back(
            {"indefinite " + std::to_string(seed), indefinite(seed, kSmall).matrix.pattern()});
    }
    named.push_back({"singular", singular(4, kSmall, 2).matrix.pattern()});
    return named;
}

}

Permutation natural_of(Index size)
{
    std::vector<Index> order(to_size(size));
    std::iota(order.begin(), order.end(), Index{0});
    return Permutation(std::move(order));
}

Permutation amd_of(const Pattern &pattern)
{
    Env env;
    TimingTree tree;
    linalg::Amd amd;
    amd.prepare(pattern.size(), pattern.entries());
    return amd.order(pattern, {}, {env.stream(), tree});
}

Permutation postordered(const Case &item)
{
    const std::vector<Index> parent =
        elimination_tree(Adjacency(item.pattern, item.permutation.inverse()));
    const std::vector<Index> order = postorder(Children(parent));
    std::vector<Index> moved;
    for (const Index k : order)
    {
        moved.push_back(item.permutation.order()[to_size(k)]);
    }
    return Permutation(std::move(moved));
}

std::vector<Case> cases()
{
    Engine engine(17);
    std::vector<Case> all;
    for (Named &named : patterns())
    {
        const Index size = named.pattern.size();
        all.push_back({named.name + " natural", named.pattern, natural_of(size)});
        all.push_back(
            {named.name + " shuffled", named.pattern, Permutation(shuffled(engine, size))});
        all.push_back({named.name + " amd", named.pattern, amd_of(named.pattern)});
    }
    return all;
}

}
