#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::linalg
{

struct Nodes
{
    std::vector<Index> of;
    std::vector<Index> lead;
    std::vector<Index> follow;
};

Nodes nodes_of(std::span<const Index> pairs, std::span<const std::int8_t> signs);
Pattern compressed(const Pattern &graph, const Nodes &nodes);
void expand(const Nodes &nodes, std::span<const Index> order, std::span<Index> rows);

}
