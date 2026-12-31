#pragma once

#include "core/numeric/tolerances.hpp"
#include "expr/analysis/curvature/curvature.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::relax
{

std::vector<Interval> box_of(const Model &model, const Tolerances &tolerances);
Shapes shapes_of(const Model &model, const Tolerances &tolerances);

}
