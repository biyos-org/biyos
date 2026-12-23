#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

Real infinity_norm(std::span<const Real> values) noexcept;
Real one_norm(std::span<const Real> values) noexcept;
Real two_norm(std::span<const Real> values) noexcept;

}
