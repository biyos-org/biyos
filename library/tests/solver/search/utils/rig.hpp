#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/result.hpp"
#include "solver/search/node.hpp"
#include "tree/domain.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::test
{

struct Setup
{
    bool presolve = true;
    std::optional<int> limit = std::nullopt;
    std::optional<Real> time = std::nullopt;
    std::optional<Band> feasibility = std::nullopt;
};

class Rig
{
  public:
    explicit Rig(Model built, const Setup &setup = {});
    Rig(const Rig &) = delete;
    Rig &operator=(const Rig &) = delete;

    solver::search::NodeResult solve(std::span<const Real> lower, std::span<const Real> upper);
    solver::Result relaxation(std::span<const Real> lower, std::span<const Real> upper);
    Real dual(const solver::Result &relaxed,
              std::span<const Real> lower,
              std::span<const Real> upper);
    Real noise(Real value) const;

    Env env;
    Lookup lookup;
    Tolerances tolerances{lookup};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Model model;
    Evaluation evaluation{model, env.stream(), env.pool()};
    std::vector<Real> start;
    solver::mpcc::Lift lift;
    solver::nlp::Problem problem;
    solver::mpcc::Measure measure;
    presolve::Engine engine{env.registry(), lookup};
    presolve::Reduction reduction;
    solver::nlp::Presolved presolved{problem, reduction, engine};
    Deadline deadline{lookup, env.clock(), env.interrupt()};
    solver::search::NodeSolve node;
};

}
