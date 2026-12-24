#pragma once

#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "ipm/block/block.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/form/problem.hpp"

#include <span>
#include <string>
#include <vector>

namespace biyos::ipm
{

struct Slice
{
    ConeKind kind = ConeKind::Nonnegative;
    std::vector<Real> parameters;
    Selection selection;
};

std::string cone_fault(const Conic &cone, const Problem &problem);
std::vector<Slice> slices_of(std::span<const Conic> cones, const Layout &layout);

}
