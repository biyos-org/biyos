#pragma once

#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/audit.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"

namespace biyos::solver::nlp
{

struct Postsolve
{
    Presolved &presolved;
    const presolve::Reduction &reduction;
    const presolve::Engine &engine;
};

class Referee final : public ipm::Exit
{
  public:
    Referee(const ipm::Form &form,
            Postsolve postsolve,
            ipm::Problem &problem,
            mpcc::Measure measure,
            const Lookup &lookup,
            stopping::Policy policy,
            Timing timing);

    bool accepts(const ipm::Iterate &iterate) override;
    const Point &recover(const ipm::Iterate &iterate);
    const stopping::Report &verify(const Point &point);

  private:
    Point &expand(const ipm::Iterate &iterate);

    const presolve::Reduction &reduction_;
    const presolve::Engine &engine_;
    Expansion expansion_;
    Audit audit_;
    Recheck recheck_;
    stopping::Policy policy_;
    Timing timing_;
};

}
