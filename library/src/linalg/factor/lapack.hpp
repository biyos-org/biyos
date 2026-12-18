#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <memory>
#include <span>
#include <vector>

namespace biyos::linalg
{

class Lapack final : public LinearSolver
{
  public:
    Lapack(std::unique_ptr<Scaling> scaling, Real small);

    Capabilities capabilities() const noexcept override;

  private:
    void do_analyse(const Pattern &pattern,
                    const Hints &hints,
                    Report &report,
                    Timing timing) override;
    void do_factor(std::span<const Real> values,
                   Report &report,
                   Timing timing,
                   const Deadline *deadline) override;
    void do_solve(Part part, Tile<Real> panel, Timing timing) override;
    bool do_improve() override;

    void scatter(std::span<const Real> values);
    void rescale(std::span<const Real> values, Timing timing);
    void count(std::span<const Real> values, Report &report);
    bool finite() const noexcept;

    std::unique_ptr<Scaling> scaling_;
    Real small_;
    bool hinted_ = false;
    Scale scale_;
    std::vector<Real> pivot_scale_;
    std::vector<Real> references_;
    std::vector<Real> floors_;
    Pattern pattern_{0, {0}, {}};
    Block dense_{0, 0};
    Ldl ldl_ = ldl_for(0);
    Workspace work_ = workspace_for(0);
    std::vector<Index> order_;
};

}
