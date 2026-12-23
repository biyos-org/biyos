#pragma once

#include "core/options/lookup.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "solver/nlp/problem.hpp"

namespace biyos::test
{

solver::nlp::Problem adapted(const Model &model, Evaluation &evaluation, const Lookup &lookup);

}
