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

Inertia inertia_of(const Ldl &ldl, Real threshold);
Inertia inertia_of(const Ldl &ldl, Real threshold, std::vector<Index> &zeros);
Inertia inertia_of(const Ldl &ldl,
                   Real threshold,
                   std::span<const Real> scale,
                   std::vector<Index> &zeros);

}
