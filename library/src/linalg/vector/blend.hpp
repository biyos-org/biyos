#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

void blend(std::span<const Real> from,
           std::span<const Real> to,
           Real t,
           std::span<Real> out) noexcept;

}
