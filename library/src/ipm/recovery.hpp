#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/utils/trial.hpp"

#include <span>

namespace biyos::ipm
{

struct Goal
{
    const Globalization &globalization;
    Real theta = 0.0;
    Real mu = 0.0;
};

struct Target
{
    Line &line;
    Goal goal;
    Recorder &recorder;
    Exit *referee = nullptr;
};

struct Inner
{
    Problem &problem;
    Restoration &brick;
    Form &outer;
};

struct Landing
{
    Iterate point;
    Values values;
};

bool reached(const Measures &measures, const Goal &goal);

class Recovery
{
  public:
    Recovery(Inner inner,
             const Registry &registry,
             const Lookup &lookup,
             Stopping preset,
             const Deadline &deadline,
             Timing timing);

    Resumed run(const Entry &entry, Span span, const Target &target);
    void recover(std::span<Real> x, std::span<Real> s);
    const Landing &land();
    void multipliers(Iterate &outer);

  private:
    Real again(Real mu);

    Restoration &brick_;
    Form &outer_;
    Form form_;
    Engine engine_;
    Iterate start_;
    Landing landing_;
    std::vector<Real> rows_;
    std::vector<Real> residual_;
    Timing timing_;
};

}
