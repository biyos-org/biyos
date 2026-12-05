#pragma once

#include "core/numbers.hpp"
#include "core/triangle/triangle.hpp"

namespace biyos::cbf
{

Real doubled(triangle::Cell cell, Real value) noexcept;
Real halved(triangle::Cell cell, Real value) noexcept;
bool halvable(Real value) noexcept;

}
