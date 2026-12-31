#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/supernodes.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

struct Node
{
    Index start;
    Index stop;
    Index front;
    Index parent;
    bool pending = false;

    Index columns() const noexcept { return stop - start; }
    Index contribution() const noexcept { return front - columns(); }
};

struct Assembly
{
    std::vector<Node> nodes;
    std::vector<Index> order;
    Offset stack;
};

std::vector<Index> parents_of(std::span<const Node> nodes);
Assembly assembly_of(const Supernodes &supernodes, std::span<const Index> owner);

}
