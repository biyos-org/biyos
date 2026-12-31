#include "symbolic/blocks.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/flops.hpp"
#include "linalg/symbolic/sources.hpp"
#include "linalg/symbolic/stack.hpp"

#include <vector>

namespace biyos::test
{

using linalg::symbolic::Node;
using linalg::symbolic::Sources;
using linalg::symbolic::Tree;

Tree with_blocks(Tree tree)
{
    tree.flops.clear();
    for (Node &node : tree.nodes)
    {
        node.pending = false;
        tree.flops.push_back(flops_of(node));
    }
    tree.sources = Sources(std::vector<Offset>(tree.nodes.size() + 1, 0), {});
    tree.statistics.stack = stack_of(tree.nodes);
    return tree;
}

}
