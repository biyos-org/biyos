#pragma once

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "io/cbf/reader/instance.hpp"

#include <vector>

namespace biyos::cbf
{

void append_matrix_functions(Instance &instance,
                             std::vector<Real> &constants,
                             std::vector<Offset> &starts,
                             std::vector<LinearTerm> &terms);

}
