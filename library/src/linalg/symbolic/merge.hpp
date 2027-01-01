#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/columns/counts.hpp"
#include "linalg/symbolic/supernodes.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

struct Costs
{
    Offset front = 6000;
    Offset block = 60;
    Offset addition = 30;
    Offset fill = 60;
    Offset solve = 17;
};

Offset cost_of(const Node &node, const Costs &costs) noexcept;
Offset cost_of(std::span<const Node> nodes, const Costs &costs) noexcept;
Offset solving_of(Index front, Index columns, const Costs &costs) noexcept;
Offset solving_of(std::span<const Node> nodes, const Costs &costs) noexcept;
std::vector<Index> merged(const Supernodes &supernodes, const Counts &counts, const Costs &costs);

}
