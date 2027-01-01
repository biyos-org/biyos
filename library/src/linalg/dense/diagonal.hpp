#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

struct Diagonal
{
    std::span<const Real> main;
    std::span<const Real> below;
    std::span<const Index> sizes;
};

}
