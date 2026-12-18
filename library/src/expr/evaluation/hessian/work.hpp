#pragma once

#include "core/numbers.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos
{

constexpr std::size_t kLanes = 16;

enum class Method
{
    Dense,
    Coloring,
    Pushing,
};

struct Choice
{
    Offset pushes;
    std::size_t directions;
    Offset length;
    Method sweep;
};

std::vector<std::size_t> widths_of(std::size_t lanes);
std::size_t class_of(std::span<const std::size_t> widths, std::size_t directions) noexcept;
Offset sweeps_of(std::size_t directions) noexcept;
Offset cells_of(std::size_t size) noexcept;
Offset work_of(Method method, const Choice &choice) noexcept;
Offset dense_work(std::size_t size, Offset length) noexcept;
bool coloring_pays(Offset visits, const Choice &choice) noexcept;
Method method_of(const Choice &choice) noexcept;

}
