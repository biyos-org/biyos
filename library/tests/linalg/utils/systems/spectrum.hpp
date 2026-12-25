#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/block.hpp"
#include "systems.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::test
{

Real largest(std::span<const Real> values);
bool all_missing(std::span<const Real> values);
std::vector<Real> eigenvalues(const linalg::Block &dense);
Inertia inertia_of(std::span<const Real> eigenvalues);
linalg::Block with_spectrum(std::span<const Real> values, std::uint64_t seed);
linalg::Block scaled(const linalg::Block &a, Real factor);

}
