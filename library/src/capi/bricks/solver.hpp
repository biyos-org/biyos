#pragma once

#include "biyos/biyos.h"
#include "capi/bricks/bound.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace biyos::capi
{

class UserSolver final : public linalg::LinearSolver
{
  public:
    using Role = linalg::LinearSolver;
    using Table = BIYOS_ldl;

    static constexpr std::size_t kFirst = offsetof(BIYOS_ldl, newinst);

    explicit UserSolver(const Bound<BIYOS_ldl> &bound);
    ~UserSolver() override;

    static void check(const BIYOS_ldl &table);

    Capabilities capabilities() const noexcept override;

  private:
    void do_analyse(const linalg::Pattern &pattern,
                    const linalg::Hints &hints,
                    linalg::Report &report,
                    Timing timing) override;
    void do_factor(std::span<const Real> values,
                   linalg::Report &report,
                   Timing timing,
                   const Deadline *deadline) override;
    void do_solve(linalg::Part part, linalg::Tile<Real> panel, Timing timing) override;
    bool do_improve() override;

    BIYOS_ldl table_;
    std::string label_;
    BIYOS_mask flags_ = 0;
    void *instance_ = nullptr;
    Index size_ = 0;
    std::vector<BIYOS_offset> counts_;
    std::vector<BIYOS_int> signs_;
    std::vector<BIYOS_index> zeros_;
};

}
