#pragma once

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/tape/frame.hpp"
#include "expr/tape/tape.hpp"

#include <span>

namespace biyos
{

struct Bends
{
    Real xx;
    Real xy;
    Real yy;
};

inline Real scaled(Real tangent, Real factor) noexcept
{
    return is_zero(tangent) ? 0.0 : tangent * factor;
}

bool curved(Real exponent) noexcept;
Bends bends_of(const Instruction &instruction,
               const Frame &frame,
               std::span<const Real> partials) noexcept;

}
