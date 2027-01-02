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

struct Load
{
    Offset factor = 0;
    Offset side = 0;

    void add(const Load &load) noexcept;
    void remove(const Load &load) noexcept;
    Offset total(Offset sides) const noexcept;
};

struct Grown
{
    Index columns;
    Index front;
    bool closed;
};

Load load_of(const Node &planned, const Grown &grown, const Costs &costs) noexcept;
Load load_of(const Node &node, const Costs &costs) noexcept;
Load load_of(std::span<const Node> nodes, const Costs &costs) noexcept;
std::vector<Index> merged(const Supernodes &supernodes, const Counts &counts, const Costs &costs);

}
