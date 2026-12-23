#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"
#include "presolve/side.hpp"

#include <optional>
#include <span>

namespace biyos::presolve
{

struct Relation
{
    Noisy constant;
    Real coefficient;
    Real chained;
    Bounds bounds;
};

enum class Outcome
{
    Same,
    Tightened,
    Crossed,
};

struct Source
{
    Real bound;
    Band own;
    Real scale;
};

Noisy bound_of(const Column &column, Side side, const Tolerances &tolerances) noexcept;
std::optional<Noisy> constant_of(const Matrix &matrix, Index row) noexcept;
Real chained_of(const Matrix &matrix, Index row, const Tolerances &tolerances) noexcept;
Reach reach_of(Real allowance, Real chained, Real rounding, Real scale) noexcept;
Noisy given_of(Real bound, Band own, const Tolerances &tolerances) noexcept;
bool tighter(Side side, Noisy derived, Real bound) noexcept;
Band tightest_of(std::span<const Source> sources,
                 Real rounding,
                 const Tolerances &tolerances) noexcept;
std::optional<Real> meet(Side side, Derived derived, Noisy opposite) noexcept;
bool conflicts(Side side, Noisy derived, Noisy opposite) noexcept;
std::optional<Candidates> candidates_of(const Relation &relation,
                                        const Tolerances &tolerances) noexcept;
Outcome tighten(Column &column,
                const Candidate &candidate,
                Index from,
                const Tolerances &tolerances) noexcept;
bool admits(const Origins &origins,
            Real value,
            const Bounds &user,
            const Tolerances &tolerances) noexcept;

}
