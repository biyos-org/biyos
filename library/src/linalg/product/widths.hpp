#pragma once

#include "linalg/product/cells.hpp"

#include <span>

namespace biyos::linalg
{

std::span<const Cells *const> usable() noexcept;
const Cells &widest() noexcept;

}
