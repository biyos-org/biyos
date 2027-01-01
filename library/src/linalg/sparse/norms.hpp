#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>

namespace biyos::linalg
{

enum class Pairing
{
    Chained,
    Paired,
};

void column_largest(const Pattern &pattern,
                    std::span<const Real> values,
                    std::span<const Real> scale,
                    Pairing pairing,
                    std::span<Real> largest) noexcept;

}
