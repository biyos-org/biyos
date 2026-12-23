#pragma once

#include "core/numeric/tolerances.hpp"
#include "expr/analysis/curvature/curvature.hpp"
#include "model/model.hpp"

namespace biyos::relax
{

Shapes shapes_of(const Model &model, const Tolerances &tolerances);

}
