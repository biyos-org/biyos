#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/columns/counts.hpp"
#include "linalg/symbolic/supernodes.hpp"

#include <vector>

namespace biyos::linalg::symbolic
{

struct Costs
{
    Offset front = 6000;
    Offset block = 60;
    Offset addition = 30;
    Offset fill = 60;
};

std::vector<Index> merged(const Supernodes &supernodes, const Counts &counts, const Costs &costs);

}
