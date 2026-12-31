#pragma once

#include "linalg/product/cells.hpp"
#include "linalg/product/walk.hpp"

#include <cstddef>

namespace biyos::linalg
{

constexpr std::size_t kPackTerms = 32;
constexpr std::size_t kPackSide = 64;

void subtract_packed(const Cells &cells, const Operands &operands, Size size) noexcept;

}
