#pragma once

#include "core/numbers.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/sparse/block.hpp"
#include "systems.hpp"

#include <span>

namespace biyos::test
{

linalg::Block permuted(const linalg::Block &a, std::span<const Index> permutation);
linalg::Block rebuilt(const linalg::Block &front, const linalg::Elimination &elimination);
Real largest_multiplier(const linalg::Block &front, const linalg::Elimination &elimination);
Inertia inertia_after(const linalg::Block &front, const linalg::Elimination &elimination);

}
