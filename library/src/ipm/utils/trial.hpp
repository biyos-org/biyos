#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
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
         const Tolerances &tolerances,
         Point point,
         Methods methods,
         Timing timing);

    Measures current(Real mu) override;
    Slope slope() override;
    Slope slope(const Iterate &direction);
    Real unmoved() override;
    Real price() override;
    Measures at(Real alpha) override;
    Corrected correct(Real weight, Real mu) override;
    Corrected arc(const Iterate &direction, Real length, Real mu);
    const Iterate &correction() const noexcept;
    Measures measure(std::span<const Real> x, std::span<const Real> s);
    Measures lagrangian();
    Index nonfinite() const noexcept;

  private:
    void estimate(Real mu);
    Measures along(const Iterate &direction, Real alpha);
    void straighten();
    Measures measures_of(std::span<const Real> x,
                         std::span<const Real> s,
                         Real objective,
                         std::span<const Real> residual);

    Form &form_;
    const Blocks &blocks_;
    const Violation &violation_;
    Tolerances tolerances_;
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
    std::vector<Real> magnitudes_;
    Noise noise_;
    Residuals right_;
    Iterate correction_;
    Index nonfinite_ = 0;
};

}
