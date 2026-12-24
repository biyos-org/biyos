#pragma once

#include "basis.hpp"
#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/lu/lu.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/form/form.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

simplex::Matrix matrix_of(Index height, const std::vector<Column> &columns);
simplex::Matrix random_matrix(Engine &engine, Index size, Index extras);
simplex::Basis basis_with(Index rows, Index variables, const std::vector<Index> &basics);
simplex::Basis slack_basis(const simplex::Matrix &columns);
std::vector<Index> held(const simplex::Basis &basis);
std::vector<basis::Status> statuses_of(const simplex::Basis &basis);
Basis view_of(const simplex::Matrix &columns, const simplex::Basis &basis);
std::vector<Real> dense_column(const simplex::Matrix &columns, Index variable);
std::vector<Real> unit_vector(Index size, Index position);
Index largest(std::span<const Real> x);
void expect_solves(linalg::Lu lu, const Basis &basis);

}
