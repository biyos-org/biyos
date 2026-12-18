#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"

#include <optional>
#include <span>

namespace biyos::presolve
{

enum class Side
{
    Lower,
    Upper,
};

struct Reach
{
    Real full;
    Real own;
};

struct Derived
{
    Real value;
    Reach reach;
};

struct Source
{
    Real bound;
    Band own;
    Real scale;
};

Side opposite(Side side) noexcept;
Real &bound_at(Bounds &bounds, Side side) noexcept;
Real bound_at(const Bounds &bounds, Side side) noexcept;
Origin &origin_at(Origins &origins, Side side) noexcept;
const Origin &origin_at(const Origins &origins, Side side) noexcept;
Noisy bound_of(const Column &column, Side side, const Tolerances &tolerances) noexcept;
std::optional<Noisy> constant_of(const Matrix &matrix, Index row) noexcept;
Real chained_of(const Matrix &matrix, Index row, const Tolerances &tolerances) noexcept;
Reach reach_of(Real allowance, Real chained, Real rounding, Real scale) noexcept;
Noisy given_of(Real bound, Band own, const Tolerances &tolerances) noexcept;
bool tighter(Side side, Noisy derived, Real bound) noexcept;
Band tightest_of(std::span<const Source> sources,
                 Real rounding,
                 const Tolerances &tolerances) noexcept;
std::optional<Real> meet(Derived derived, Noisy opposite) noexcept;
bool conflicts(Side side, Noisy derived, Noisy opposite) noexcept;
bool admits(const Origins &origins,
            Real value,
            const Bounds &user,
            const Tolerances &tolerances) noexcept;

}
