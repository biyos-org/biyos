#pragma once

#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"

namespace biyos::presolve
{

bool proves(const Matrix &matrix, const Conflict &conflict, const Tolerances &tolerances) noexcept;

}
