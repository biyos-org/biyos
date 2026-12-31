#pragma once

#include "core/numbers.hpp"

#include <cstddef>
#include <span>

namespace biyos::linalg
{

template <typename T> struct Strided
{
    T *data;
    std::size_t stride;
};

struct Operands
{
    Strided<Real> target;
    Strided<const Real> l;
    Strided<const Real> w;
    std::size_t terms;
};

using Cell = void (*)(const Operands &operands) noexcept;
using Pass = void (*)(const Operands &operands, std::size_t rows) noexcept;

struct Cells
{
    std::span<const Cell> one;
    std::span<const Cell> two;
    std::span<const Pass> passes;
};

extern const Cells kBaseCells;

}
