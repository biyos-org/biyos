#pragma once

#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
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
    Residuals(Counts counts, Index duals);

    Parts dual;
    std::vector<Real> primal;
    std::vector<Real> scratch;
    std::vector<Real> gaps;
};

std::vector<stopping::Entry> entries_of(const Bounds &bounds);
void measure(const Form &form,
             const Blocks &blocks,
             const Values &values,
             const Iterate &iterate,
             Real mu,
             Residuals &residuals,
             Timing timing);

class Recorder
{
  public:
    Recorder(const Form &form, const Blocks &blocks);

    stopping::Record record(const Values &values,
                            const Iterate &iterate,
                            const Residuals &residuals,
                            Timing timing);

  private:
    const Form &form_;
    const Blocks &blocks_;
    std::vector<Real> x_;
    std::vector<Real> u_;
    std::vector<Real> gaps_;
    std::vector<stopping::Entry> bounds_;
    std::vector<stopping::Entry> rows_;
};

}
