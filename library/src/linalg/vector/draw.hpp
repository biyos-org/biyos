#pragma once

#include "core/numbers.hpp"

#include <random>
#include <span>

namespace biyos::linalg
{

Real drawn(std::mt19937_64 &draws) noexcept;
void draw(std::mt19937_64 &draws, std::span<Real> values, Real largest) noexcept;

}
