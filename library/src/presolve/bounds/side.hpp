#pragma once

#include "core/numbers.hpp"
#include "presolve/matrix.hpp"

#include <array>
#include <optional>

namespace biyos::presolve
{

enum class Side
{
    Lower,
    Upper,
};

inline constexpr std::array kSides{Side::Lower, Side::Upper};

struct Reach
{
    Real full;
    Real radius;
};

struct Derived
{
    Real value;
    Real rounding;
    Reach reach;
    Real outward;
};

struct Candidate
{
    Side side;
    Derived derived;
};

using Candidates = std::array<std::optional<Candidate>, kSides.size()>;

Side opposite(Side side) noexcept;
Side side_of(Side side, Real factor) noexcept;
Real &bound_at(Bounds &bounds, Side side) noexcept;
Real bound_at(const Bounds &bounds, Side side) noexcept;
Origin &origin_at(Origins &origins, Side side) noexcept;
const Origin &origin_at(const Origins &origins, Side side) noexcept;

}
