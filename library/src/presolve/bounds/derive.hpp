#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"

#include <optional>

namespace biyos::presolve
{

struct Relation
{
    Noisy constant;
    Real coefficient;
    Noisy shift;
    Real chained;
    Real spread = kInfinity;
    Real mismatch = 0.0;
    Bounds bounds;
};

enum class Outcome
{
    Same,
    Narrowed,
    Tightened,
    Crossed,
    Refused,
};

Noisy bound_of(const Limits &limits, Side side, const Tolerances &tolerances) noexcept;
std::optional<Noisy> constant_of(const Matrix &matrix, Index row) noexcept;
Real chained_of(const Matrix &matrix, Index row, const Tolerances &tolerances) noexcept;
Real spread_of(const Matrix &matrix, Index row, const Tolerances &tolerances) noexcept;
Reach reach_of(Real allowance, Real chained, Real rounding, Real scale) noexcept;
Noisy given_of(Real bound, Band own, const Tolerances &tolerances) noexcept;
bool tighter(Side side, Noisy derived, Real bound) noexcept;
std::optional<Candidates> candidates_of(const Relation &relation,
                                        const Tolerances &tolerances) noexcept;
std::optional<Real> meet(Side side, Derived derived, Noisy opposite) noexcept;
bool conflicts(Side side, Noisy derived, Noisy opposite) noexcept;
bool stops(Outcome outcome) noexcept;
Outcome tighten(Limits &limits,
                const Candidates &candidates,
                Index from,
                const Tolerances &tolerances) noexcept;
bool admits(const Origins &origins,
            Real value,
            const Bounds &user,
            const Tolerances &tolerances) noexcept;

}
