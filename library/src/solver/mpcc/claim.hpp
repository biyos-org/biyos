#pragma once

#include "core/stopping/convergence/complements.hpp"
#include "core/stopping/stopping.hpp"
#include "model/model.hpp"

namespace biyos::solver::mpcc
{

stopping::Corners corners_of(const Complement &record,
                             stopping::Case at,
                             stopping::Duals duals) noexcept;

}
