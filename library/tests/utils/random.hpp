#pragma once

#include "core/numbers.hpp"

#include <cstddef>
#include <random>

namespace biyos::test
{

using Engine = std::mt19937_64;

inline Real unit(Engine &engine)
{
    return static_cast<Real>(engine() >> 11) * 0x1p-53;
}

inline std::size_t pick(Engine &engine, std::size_t n)
{
    return static_cast<std::size_t>(engine() % n);
}

}
