#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/block.hpp"
#include "systems.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

Real largest(std::span<const Real> values);
std::vector<Real> eigenvalues(const linalg::Block &dense);
Inertia inertia_of(std::span<const Real> eigenvalues);

}
