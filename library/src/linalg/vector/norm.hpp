#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

Real infinity_norm(std::span<const Real> values) noexcept;

}
