#pragma once

#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"

#include <optional>

namespace biyos::presolve
{

std::optional<Conflict> unmet(const Matrix &matrix, const Tolerances &tolerances) noexcept;

}
