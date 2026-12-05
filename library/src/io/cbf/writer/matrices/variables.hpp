#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::cbf
{

struct MatrixVariable
{
    Index cone;
    Index first;
    Index order;
};

Index order_in(const Model &model, Index cone);
std::vector<MatrixVariable> claim_matrix_variables(const Model &model, std::vector<Index> &owner);

}
