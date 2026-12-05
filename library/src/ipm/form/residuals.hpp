#pragma once

#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"

#include <vector>

namespace biyos::ipm
{

struct Parts
{
    std::vector<Real> x;
    std::vector<Real> s;
};

struct Residuals
{
    explicit Residuals(Counts counts);

    Parts dual;
    std::vector<Real> primal;
    Parts lower;
    Parts upper;
};

void measure(const Form &form,
             const Values &values,
             const Iterate &iterate,
             Real mu,
             Residuals &residuals,
             Timing timing);

class Recorder
{
  public:
    explicit Recorder(const Form &form);

    stopping::Record record(const Values &values,
                            const Iterate &iterate,
                            const Residuals &residuals,
                            Timing timing);

  private:
    const Form &form_;
    std::vector<Real> x_;
    Parts lower_;
    Parts upper_;
    std::vector<Real> multipliers_;
    std::vector<stopping::Entry> bounds_;
    std::vector<stopping::Entry> rows_;
};

}
