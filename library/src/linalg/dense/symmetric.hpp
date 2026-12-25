#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <limits>
#include <string_view>

namespace biyos::linalg
{

constexpr Real kMissing = std::numeric_limits<Real>::quiet_NaN();

Index order_of(Tile<const Real> a, std::string_view object);
bool finite_lower(Tile<const Real> a) noexcept;
void copy_lower(Tile<const Real> a, Tile<Real> lower) noexcept;

}
