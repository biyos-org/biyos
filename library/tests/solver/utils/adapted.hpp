#pragma once

#include "core/options/lookup.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/verify.hpp"

namespace biyos::test
{

solver::nlp::Problem adapted(const Model &model, Evaluation &evaluation, const Lookup &lookup);
solver::mpcc::Measure measured(const Model &model, Evaluation &evaluation, const Lookup &lookup);
solver::nlp::Recheck rechecked(const Model &model,
                               solver::nlp::Problem &problem,
                               Evaluation &evaluation,
                               const Lookup &lookup);

}
