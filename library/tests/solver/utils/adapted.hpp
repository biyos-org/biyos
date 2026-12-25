#pragma once

#include "core/options/lookup.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/build/problem.hpp"

namespace biyos::test
{

solver::nlp::Problem adapted(const Model &model, Evaluation &evaluation, const Lookup &lookup);
solver::mpcc::Measure measured(const Model &model, Evaluation &evaluation, const Lookup &lookup);

}
