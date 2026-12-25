#pragma once

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/build/records.hpp"

#include <vector>

namespace biyos::solver::nlp
{

struct Lowered
{
    Records variables;
    Records rows;
    std::vector<Index> functions;
    std::vector<ipm::Conic> cones;
};

Lowered lowered_of(const Model &model, const mpcc::Lift &lift);

}
