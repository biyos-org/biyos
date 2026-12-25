#pragma once

#include "model/model.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/referee.hpp"

namespace biyos::solver
{

struct Root
{
    const Model &model;
    nlp::Problem &problem;
    nlp::Postsolve postsolve;
    const mpcc::Measure &measure;
    const mpcc::Lift &lifted;
};

}
