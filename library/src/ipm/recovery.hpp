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
#include <vector>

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
};

struct Inner
{
    Problem &problem;
    Restoration &brick;
    const Form &outer;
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

    Resumed run(const Entry &entry, Index first, const Target &target);
    void recover(std::span<Real> x, std::span<Real> s);
    stopping::Multipliers multipliers() noexcept;

  private:
    Restoration &brick_;
    const Form &outer_;
    Form form_;
    Engine engine_;
    Iterate start_;
    Parts net_;
    std::vector<Real> x_;
    std::vector<Real> s_;
    Timing timing_;
};

}
