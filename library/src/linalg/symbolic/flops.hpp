#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/sources.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

Offset flops_of(const Node &node) noexcept;
Offset extra_of(Index columns, Index front, Index rows) noexcept;
std::vector<Offset> flops_of(std::span<const Node> nodes, const Sources &sources);

}
