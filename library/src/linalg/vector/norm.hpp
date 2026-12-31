#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

Real infinity_norm(std::span<const Real> values) noexcept;
Real excess_norm(std::span<const Real> values, std::span<const Real> noise) noexcept;
Real one_norm(std::span<const Real> values) noexcept;
Real two_norm(std::span<const Real> values) noexcept;

}
