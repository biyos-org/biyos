#pragma once

#include "core/numbers.hpp"
#include "io/cbf/reader/body.hpp"
#include "io/cbf/reader/instance.hpp"

#include <vector>

namespace biyos::cbf
{

Offset n_cells_in(const std::vector<Matrix> &matrices) noexcept;
void read_matrix_variables(Body &body, Instance &instance);
void read_matrix_constraints(Body &body, Instance &instance);
void read_objective_matrices(Body &body, Instance &instance);
void read_matrices(Body &body, Instance &instance);
void read_matrix_terms(Body &body, Instance &instance);
void read_matrix_constants(Body &body, Instance &instance);

}
