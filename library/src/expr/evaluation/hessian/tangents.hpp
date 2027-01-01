#pragma once

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/tape/frame.hpp"
#include "expr/tape/tape.hpp"

#include <cstddef>
#include <span>

namespace biyos
{

struct Tangents
{
    std::span<Real> slots;
    std::span<Real> running;
    std::span<Real> prefix;
    std::size_t lanes;
};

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

std::size_t widest_product(const Tape &tape) noexcept;
bool curved(Real exponent) noexcept;
Bends bends_of(const Instruction &instruction,
               const Frame &frame,
               std::span<const Real> partials) noexcept;
void partial_tangents(const Instruction &instruction,
                      const Frame &frame,
                      const Tangents &tangents,
                      std::span<const Real> partials,
                      std::span<Real> out) noexcept;

}
