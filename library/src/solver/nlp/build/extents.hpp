#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"

#include <span>
#include <vector>

namespace biyos::solver::nlp
{

std::vector<ipm::Extent> extents_of(const Model &model,
                                    std::span<const Index> functions,
                                    const ipm::Bounds &box,
                                    const Tolerances &tolerances);

}
