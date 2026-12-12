#pragma once

#include "core/numbers.hpp"
#include "linalg/order/order.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::linalg
{

std::vector<Index> matching_of(const Pattern &graph, std::span<const std::int8_t> signs);
void check_adjacent(const Pattern &graph, std::span<const Index> pairs);
std::vector<Index> pairs_of(const Pattern &graph, const Ordering::Hints &hints);

}
