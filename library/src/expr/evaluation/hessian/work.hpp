#pragma once

#include "core/numbers.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos
{

constexpr std::size_t kLanes = 16;

std::vector<std::size_t> widths_of(std::size_t lanes);
std::size_t class_of(std::span<const std::size_t> widths, std::size_t size) noexcept;
Offset sweeps_of(std::size_t directions) noexcept;
Offset dense_work(std::size_t size, Offset length) noexcept;

}
