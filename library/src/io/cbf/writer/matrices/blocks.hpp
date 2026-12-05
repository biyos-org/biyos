#pragma once

#include "core/numbers.hpp"
#include "io/cbf/writer/columns.hpp"
#include "io/cbf/writer/matrices/variables.hpp"
#include "io/cbf/writer/rows.hpp"
#include "model/model.hpp"

#include <ostream>
#include <span>
#include <vector>

namespace biyos::cbf
{

std::vector<Index> matrix_constraints_of(const Model &model, const Columns &columns);
void print_matrix_variables(std::ostream &output, std::span<const MatrixVariable> matrices);
void print_matrix_constraints(std::ostream &output,
                              const Model &model,
                              std::span<const Index> matrices);
void print_objective_matrices(std::ostream &output, const Model &model, const Columns &columns);
void print_matrices(std::ostream &output,
                    const Model &model,
                    const Columns &columns,
                    const Rows &rows);
void print_matrix_terms(std::ostream &output, const Model &model, std::span<const Index> matrices);
void print_matrix_constants(std::ostream &output,
                            const Model &model,
                            std::span<const Index> matrices);

}
