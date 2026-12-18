#pragma once

#include "core/numbers.hpp"
#include "linalg/numeric/budget.hpp"

#include <cstddef>
#include <span>

namespace biyos::linalg
{

inline constexpr std::size_t kTopLane = 0;

struct Layout
{
    Offset threshold;
    Offset top;

    bool in_place(const numeric::Room &task) const noexcept;
    Offset lane(std::size_t lane) const noexcept;
    Offset kept(const numeric::Room &task) const noexcept;
};

Layout layout_of(std::span<const numeric::Room> tasks, Offset top, std::size_t lanes) noexcept;

}
