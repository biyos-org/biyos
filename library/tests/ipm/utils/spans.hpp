#pragma once

#include "core/timing/timer.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos::test
{

using Spans = std::vector<std::pair<std::string_view, std::int64_t>>;

inline Spans spans(const TimingTree &tree, std::size_t parent)
{
    Spans found;
    for (const TimingTree::Node &node : tree.nodes())
    {
        if (node.parent == parent)
        {
            found.emplace_back(node.name, node.count);
        }
    }
    return found;
}

inline std::size_t child(const TimingTree &tree, std::size_t parent, std::string_view name)
{
    const std::span<const TimingTree::Node> nodes = tree.nodes();
    for (std::size_t k = 0; k < nodes.size(); ++k)
    {
        if (nodes[k].parent == parent && nodes[k].name == name)
        {
            return k;
        }
    }
    return TimingTree::kNone;
}

inline std::size_t top(const TimingTree &tree, std::string_view name)
{
    return child(tree, TimingTree::kNone, name);
}

}
