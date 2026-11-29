#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Lapack final : public LinearSolver
{
  public:
    Capabilities capabilities() const noexcept override;

  private:
    void do_analyse(const Pattern &pattern,
                    const Hints &hints,
                    Report &report,
                    Timing timing) override;
    void do_factor(std::span<const Real> values, Report &report, Timing timing) override;
    void do_solve(Part part, Tile<Real> panel, Timing timing) override;
    bool do_improve() override;

    void scatter(std::span<const Real> values);
    void count(Report &report);
    bool finite() const noexcept;

    Pattern pattern_{0, {0}, {}};
    Block dense_{0, 0};
    Ldl ldl_ = ldl_for(0);
    Workspace work_ = workspace_for(0);
    std::vector<Index> order_;
};

}
