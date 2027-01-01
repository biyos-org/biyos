#include "adapted.hpp"

#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/verify.hpp"

#include <vector>

namespace biyos::test
{

namespace
{

solver::mpcc::Lift lifted(const Model &model, Evaluation &evaluation, const Lookup &lookup)
{
    const std::vector<Real> start = solver::nlp::starts_of(model, Family::Variable);
    return solver::mpcc::lift(model, evaluation, lookup, start);
}

}

solver::nlp::Problem adapted(const Model &model, Evaluation &evaluation, const Lookup &lookup)
{
    return solver::nlp::Problem(model, evaluation, lookup, lifted(model, evaluation, lookup));
}

solver::mpcc::Measure measured(const Model &model, Evaluation &evaluation, const Lookup &lookup)
{
    return solver::mpcc::Measure(model, evaluation, lookup, lifted(model, evaluation, lookup));
}

solver::nlp::Recheck rechecked(const Model &model,
                               solver::nlp::Problem &problem,
                               Evaluation &evaluation,
                               const Lookup &lookup)
{
    return {problem, measured(model, evaluation, lookup), {model, problem.functions()}, lookup};
}

}
