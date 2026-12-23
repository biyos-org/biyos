#include "adapted.hpp"

#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/problem.hpp"

#include <vector>

namespace biyos::test
{

solver::nlp::Problem adapted(const Model &model, Evaluation &evaluation, const Lookup &lookup)
{
    const std::vector<Real> start = solver::nlp::starts_of(model, Family::Variable);
    const solver::mpcc::Lift lift = solver::mpcc::lift(model, evaluation, lookup, start);
    return solver::nlp::Problem(model, evaluation, lookup, lift);
}

}
