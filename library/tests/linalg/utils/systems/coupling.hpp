#pragma once

#include "core/numbers.hpp"

namespace biyos::test
{

inline Real coupling(Index row, Index column) noexcept
{
    constexpr Index kTurn = 64;
    return 1.0 - static_cast<Real>((37 * row + 17 * column) % kTurn) / (2.0 * kTurn);
}

}
