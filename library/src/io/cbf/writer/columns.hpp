#pragma once

#include "core/numbers.hpp"
#include "io/cbf/domains.hpp"
#include "io/cbf/writer/matrices/variables.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::cbf
{

inline constexpr Index kNone = -1;

struct Run
{
    Domain domain;
    Index size;
    Index cone;
};

struct Columns
{
    std::vector<Run> runs;
    std::vector<bool> conic;
    std::vector<MatrixVariable> matrix_variables;
    Index scalars;
};

void add_run(std::vector<Run> &runs, const Run &run);
Linear linear_of(const Variable &variable) noexcept;
bool in_matrix(const Columns &columns, Index variable) noexcept;
Columns columns_of(const Model &model);

}
