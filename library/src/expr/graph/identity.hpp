#pragma once

#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"

namespace biyos
{

bool is_identity(const Graph &graph, Offset node) noexcept;
Offset unwrapped(const Graph &graph, Offset node) noexcept;

}
