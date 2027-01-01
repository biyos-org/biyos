#pragma once

#include "core/options/lookup.hpp"
#include "ipm/form/problem.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/nlp/verify.hpp"

namespace biyos::solver
{

struct Root
{
    const Model &model;
    Evaluation &evaluation;
    nlp::Problem &problem;
    nlp::Postsolve postsolve;
    const mpcc::Measure &measure;
    const mpcc::Lift &lifted;
};

inline nlp::Recheck recheck_of(const Root &root, ipm::Problem &problem, const Lookup &lookup)
{
    return {problem, root.measure, {root.model, root.problem.functions()}, lookup};
}

}
