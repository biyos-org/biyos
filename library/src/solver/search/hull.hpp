#pragma once

#include "core/numeric/tolerances.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"
#include "tree/domain.hpp"

#include <optional>

namespace biyos::solver::search
{

std::optional<tree::Box> hull_of(const Model &model,
                                 ipm::Bounds bounds,
                                 const Tolerances &tolerances);
std::optional<tree::Box> root_of(const Model &model,
                                 const tree::Box &user,
                                 ipm::Bounds whole,
                                 const presolve::Matrix &matrix,
                                 const Tolerances &tolerances);

}
