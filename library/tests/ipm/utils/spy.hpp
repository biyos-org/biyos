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

    std::vector<std::int8_t> signs;

  private:
    void do_analyse(const linalg::Pattern &,
                    const linalg::Hints &hints,
                    linalg::Report &,
                    Timing) override
    {
        signs.assign(hints.signs.begin(), hints.signs.end());
    }
    void do_factor(std::span<const Real>, linalg::Report &, Timing) override {}
    void do_solve(linalg::Part, linalg::Tile<Real>, Timing) override {}
    bool do_improve() override { return false; }
};

}
