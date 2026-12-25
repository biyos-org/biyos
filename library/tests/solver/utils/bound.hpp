#pragma once

#include "adapted.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "relax/convexity.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/result.hpp"

#include <array>
#include <span>
#include <vector>

namespace biyos::test
{

constexpr Real kOptimum = -7.0;
constexpr std::array kVertex{1.0, 3.0};
constexpr std::array kPrices{-1.5, 0.5};
constexpr std::array kLinks{0.1, 0.2};
constexpr Real kSlip = 0x1p-55;
constexpr relax::Sides kBoth{.lower = true, .upper = true};

struct Window
{
    std::array<Real, 2> lower;
    std::array<Real, 2> upper;
};

Model lp(ObjectiveSense sense = ObjectiveSense::Minimize);
Model qp();
Model ledge(Real side, Real upper);
Model chain(Real sign, const Variable &link);

class Harness
{
  public:
    explicit Harness(Model built, solver::nlp::Region region = solver::nlp::Region::Accepted);

    solver::Point solve();
    solver::nlp::Proved proved(bool objective = true);
    solver::nlp::Bound bound(const solver::nlp::Proved &flags);
    solver::nlp::Estimate estimate(const solver::nlp::Proved &flags,
                                   std::span<const Real> x,
                                   std::span<const Real> rows);
    solver::nlp::Estimate estimate(std::span<const Real> x, std::span<const Real> rows);
    bool infeasible(std::span<const Real> x, std::span<const Real> rows);
    solver::nlp::Bound::Node node(std::span<const Real> x, std::span<const Real> rows) const;
    bool feasible(std::span<const Real> x);
    Real brute(const Window &window);
    Real widening(std::span<const Real> rows) const;
    Real shortfall(const solver::Point &point);
    Real gap(Real optimum) const;

    Env env;
    Lookup lookup{env.options()};
    Tolerances tolerances{lookup};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Model model;
    solver::nlp::Region region;
    Evaluation evaluation{model, env.stream(), env.pool()};
    solver::nlp::Problem problem = adapted(model, evaluation, lookup);
    presolve::Engine engine{env.registry(), lookup, {}};
    presolve::Reduction reduction;
    solver::nlp::Presolved presolved;
    ipm::Form form;
    std::vector<relax::Sides> sides;
};

}
