#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::test
{

class Spy final : public linalg::LinearSolver
{
  public:
    Capabilities capabilities() const noexcept override { return {}; }
    linalg::Target aimed() const noexcept { return target(); }
    void remember() noexcept override { former_ = served; }
    void recall() noexcept override { served = former_; }

    std::vector<std::int8_t> signs;
    std::vector<Real> values;
    bool refined = false;
    std::vector<linalg::Target> solves;
    int served = 0;

  private:
    void do_analyse(const linalg::Pattern &,
                    const linalg::Hints &hints,
                    linalg::Report &,
                    Timing) override
    {
        signs.assign(hints.signs.begin(), hints.signs.end());
        refined = hints.refined;
    }
    void do_factor(std::span<const Real> matrix,
                   linalg::Report &report,
                   Timing,
                   const Deadline *) override
    {
        values.assign(matrix.begin(), matrix.end());
        report.claim = linalg::Report::Claim::Exact;
    }
    void do_solve(linalg::Part, linalg::Tile<Real>, Timing) override
    {
        solves.push_back(target());
        ++served;
    }
    bool do_improve() override { return false; }

    int former_ = 0;
};

}
