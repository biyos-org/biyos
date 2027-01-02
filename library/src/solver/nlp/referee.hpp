#pragma once

#include "core/bricks/registry.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "presolve/duals.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/audit.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"

#include <optional>

namespace biyos::solver::nlp
{

struct Postsolve
{
    Presolved &presolved;
    const presolve::Reduction &reduction;
    const presolve::Engine &engine;
};

struct Policies
{
    stopping::Policy accept;
    stopping::Policy final;
};

Policies policies_of(const Registry &registry,
                     const Lookup &lookup,
                     Stopping preset,
                     const mpcc::Lift &lifted);

struct Verified
{
    stopping::Report report;
    std::optional<Excuse> excuse = {};
};

class Referee final : public ipm::Exit
{
  public:
    Referee(const ipm::Form &form,
            Postsolve postsolve,
            ipm::Problem &problem,
            Recheck recheck,
            const Lookup &lookup,
            Policies &policies,
            Timing timing);

    ipm::Ruling judge(const ipm::Iterate &iterate) override;
    std::optional<Real> share(const ipm::Iterate &iterate) override;
    bool distant() const noexcept;
    const Point &recover(const ipm::Iterate &iterate);
    const Point &recover(const ipm::Outcome &outcome);
    const Point &witness(const ipm::Iterate &iterate);
    Verified verify(const Point &point, stopping::Misses misses);
    Real settle(Point &point, const stopping::Report &verified);
    void note(const Excuse &excuse, EventLevel level) const noexcept;

  private:
    Point &expand(const ipm::Iterate &iterate);
    Point &certificate(const ipm::Iterate &iterate);
    const Point &restore(Point &point);
    const stopping::Report &verify(const Point &point,
                                   stopping::Misses misses,
                                   stopping::Policy &policy);
    std::optional<Trial> trial(const Point &point);
    std::optional<Real> hold(Point &point, bool passed);

    ipm::Problem &problem_;
    const presolve::Reduction &reduction_;
    const presolve::Engine &engine_;
    presolve::Box box_;
    Expansion expansion_;
    Audit audit_;
    Recheck recheck_;
    Policies &policies_;
    Timing timing_;
    bool distant_ = false;
};

}
