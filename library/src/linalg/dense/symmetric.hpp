#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <string_view>

namespace biyos::linalg
{

Index order_of(Tile<const Real> a, std::string_view object);
bool finite_lower(Tile<const Real> a) noexcept;
void copy_lower(Tile<const Real> a, Tile<Real> lower) noexcept;

}
