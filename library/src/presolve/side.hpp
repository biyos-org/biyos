#pragma once

#include "core/numbers.hpp"
#include "presolve/matrix.hpp"

#include <array>

namespace biyos::presolve
{

enum class Side
{
    Lower,
    Upper,
};

inline constexpr std::array kSides{Side::Lower, Side::Upper};

Side opposite(Side side) noexcept;
Real &bound_at(Bounds &bounds, Side side) noexcept;
Real bound_at(const Bounds &bounds, Side side) noexcept;
Origin &origin_at(Origins &origins, Side side) noexcept;
const Origin &origin_at(const Origins &origins, Side side) noexcept;

}
