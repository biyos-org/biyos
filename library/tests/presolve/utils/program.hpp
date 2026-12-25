#pragma once

#include "basis.hpp"
#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "corner.hpp"
#include "presolve/matrix.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::test
{

using Mask = std::uint32_t;

struct Program
{
    Basis matrix;
    std::vector<Real> costs;
    std::vector<Real> constants;
    std::vector<presolve::Range> sides;
    Mask basic = 0;
    Mask resting = 0;

    Index m() const noexcept;
    Index n() const noexcept;
};

struct Optimum
{
    Corner corner;
    std::vector<Real> values;
};

bool holds(Mask mask, Index variable) noexcept;
std::vector<Index> members_of(Mask mask);
Mask basics_of(const Corner &corner);
std::vector<basis::Status> statuses_of(const Corner &corner);
bool admits(const Program &program, Index variable, basis::Status status, Real reduced);
std::vector<Real> resting_values(const Program &program, std::span<const basis::Status> statuses);
std::vector<Real> right_side(const Program &program, std::span<const Real> values);
std::vector<Real> costs_at(const Program &program, std::span<const Index> basics);
std::vector<Real> reduced_costs(const Program &program, std::span<const Real> lambda);
bool inside(const Program &program, std::span<const Real> values);
std::vector<Mask> regular_bases(const Program &program);
std::vector<Optimum> optima_of(const Program &program, std::span<const Mask> regular);

}
