#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

void axpy(Real length, std::span<const Real> x, std::span<Real> y) noexcept;

}
