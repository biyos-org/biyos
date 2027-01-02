#pragma once

#include "core/numbers.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/pattern.hpp"

#include <memory>
#include <span>

namespace biyos::test
{

class Wrapped : public linalg::LinearSolver
{
  public:
    explicit Wrapped(std::unique_ptr<linalg::LinearSolver> inner);

    Capabilities capabilities() const noexcept override;
    void remember() noexcept override;
    void recall() noexcept override;

  protected:
    void do_factor(std::span<const Real> values,
                   linalg::Report &report,
                   Timing timing,
                   const Deadline *deadline) override;
    void do_solve(linalg::Part part, linalg::Tile<Real> panel, Timing timing) override;

  private:
    void do_analyse(const linalg::Pattern &pattern,
                    const linalg::Hints &hints,
                    linalg::Report &report,
                    Timing timing) override;
    bool do_improve() override;

    std::unique_ptr<linalg::LinearSolver> inner_;
};

}
