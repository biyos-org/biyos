#pragma once

#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

struct Supernodes
{
    std::vector<Index> starts;
    std::vector<Index> parent;
    std::vector<Index> fronts;

    Index size() const noexcept;
    Index columns(Index s) const noexcept;
};

Supernodes fundamental(std::span<const Index> parent, std::span<const Index> counts);
std::vector<Index> amalgamated(const Supernodes &supernodes, Index nemin);

}
