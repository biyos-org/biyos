#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/ldl.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

struct Inertia
{
    Index positive;
    Index negative;
    Index zero;

    Index rank() const noexcept { return positive + negative; }
    bool operator==(const Inertia &) const = default;
};

struct Pivots
{
    std::span<const Real> floors;
    std::span<const Real> scale = {};
};

Inertia inertia_of(const Ldl &ldl, Real threshold);
Inertia inertia_of(const Ldl &ldl, Real threshold, std::vector<Index> &zeros);
Inertia inertia_of(const Ldl &ldl, Pivots pivots, std::vector<Index> &zeros);

}
