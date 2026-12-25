#pragma once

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

}
