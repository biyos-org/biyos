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
#include "relax/prover.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/result.hpp"

#include <concepts>
#include <optional>
#include <span>

namespace biyos::solver
{

struct Solved
{
    nlp::Problem &problem;
    Point &point;
    Real objective;
};

class Claimant
{
  public:
    Claimant(const Model &model,
             const Registry &registry,
             const Lookup &lookup,
             const Deadline &deadline,
             Timing timing);

    Real claim(stopping::Report &report, const Solved &solved);
    bool refutes(const Solved &solved);

  private:
    relax::Prover &prover();
    void refute(stopping::Report &report, const Solved &solved);
    std::optional<Real> refuted(const Solved &solved);
    template <std::predicate<Real> Worth>
    std::optional<nlp::Openings> repaired(nlp::Bound &dual,
                                          nlp::Bound::Node node,
                                          Real objective,
                                          Worth worth);
    Real bound_of(const Solved &solved);
    bool provably_met(const Solved &solved) const;
    void raise(Real bound, Real sense) noexcept;

    const Model &model_;
    const Registry &registry_;
    const Lookup &lookup_;
    const Deadline &deadline_;
    Timing timing_;
    std::optional<relax::Prover> prover_;
    std::optional<Real> bound_;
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

}
