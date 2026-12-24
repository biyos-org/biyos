#pragma once

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"

namespace biyos
{

inline bool halvable(Real value) noexcept
{
    return identical(2.0 * (value / 2.0), value);
}

}
