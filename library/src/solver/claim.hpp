#pragma once

#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/result.hpp"

#include <span>

namespace biyos::solver
{

struct Solved
{
    const Model &model;
    nlp::Problem &problem;
    Point &point;
    Real objective;
};

bool refutable(const Model &model, const ipm::Bounds &box);
Claim warrant_of(const nlp::Problem &problem,
                 const Model &model,
                 std::span<const Real> x,
                 const Tolerances &tolerances,
                 Timing timing);
void certify(stopping::Report &report,
             Point &point,
             const Model &model,
             nlp::Problem &problem,
             const ipm::Bounds &box,
             const Lookup &lookup,
             Timing timing);
Real claim(stopping::Report &report,
           const Solved &solved,
           const Registry &registry,
           const Lookup &lookup,
           const Deadline &deadline,
           Timing timing);

}
