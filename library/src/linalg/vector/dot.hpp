#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

Real dot(std::span<const Real> x, std::span<const Real> y) noexcept;
Real dot(std::span<const Real> x, std::span<const Real> y, std::span<const Index> rows) noexcept;

}
