#pragma once

#include "core/numbers.hpp"

#include <cstdint>

namespace biyos::basis
{

enum class Status : std::uint8_t
{
    Basic,
    Lower,
    Upper,
    Zero,
};

Status nearest(Real lower, Real upper, Real value) noexcept;

}
