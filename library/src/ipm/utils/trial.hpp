#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/step/step.hpp"

#include <span>
#include <vector>

namespace biyos::ipm
{

struct Point
{
    const Values &values;
    const Iterate &iterate;
    const Iterate &direction;
    const Residuals &residuals;
};

struct Methods
{
    Kkt &kkt;
    Step &step;
};

class Line final : public Trial
{
  public:
    Line(Form &form,
         const Blocks &blocks,
         const Violation &violation,
         Point point,
         Methods methods,
         Timing timing);

    Measures current() override;
    Slope slope() override;
    Measures at(Real alpha) override;
    Corrected correct(Real weight, Real mu) override;
    const Iterate &correction() const noexcept;
    Measures measure(std::span<const Real> x, std::span<const Real> s);
    Index nonfinite() const noexcept;

  private:
    Measures along(const Iterate &direction, Real alpha);
    Measures measures_of(std::span<const Real> x,
                         std::span<const Real> s,
                         Real objective,
                         std::span<const Real> residual);

    Form &form_;
    const Blocks &blocks_;
    const Violation &violation_;
    Point point_;
    Methods methods_;
    Timing timing_;
    Values values_;
    std::vector<Real> x_;
    std::vector<Real> s_;
    std::vector<Real> u_;
    std::vector<Real> du_;
    std::vector<Real> primal_;
    std::vector<Real> chain_;
    Residuals right_;
    Iterate correction_;
    Index nonfinite_ = 0;
};

}
