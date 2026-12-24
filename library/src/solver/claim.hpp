#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/result.hpp"

namespace biyos::solver
{

struct Solved
{
    const Model &model;
    nlp::Problem &problem;
    const Point &point;
    Real objective;
};

bool refutable(const Model &model, const nlp::Problem &problem);
void certify(stopping::Report &report,
             Point &point,
             const Model &model,
             nlp::Problem &problem,
             const Lookup &lookup,
             Timing timing);
Real claim(stopping::Report &report,
           const Solved &solved,
           const Registry &registry,
           const Lookup &lookup,
           const Deadline &deadline,
           Timing timing);

}
