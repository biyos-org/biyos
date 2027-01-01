#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/newton/leeway.hpp"
#include "ipm/newton/refiner.hpp"
#include "ipm/newton/scaling.hpp"
#include "ipm/newton/slacks.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

class Augmented final : public Kkt
{
  public:
    Augmented(std::unique_ptr<linalg::Refining> refining,
              linalg::Refining::Settings settings,
              Tolerances tolerances);

  private:
    struct Slots
    {
        std::vector<Offset> hessian;
        std::vector<Offset> jacobian;
        std::vector<Offset> members;
        std::vector<Offset> scaling;
        std::vector<Offset> diagonal;
    };

    class Recovered
    {
      public:
        Recovered(Augmented &augmented, linalg::LinearSolver &solver) noexcept;

        void solve(linalg::Block &block, Timing timing);

      private:
        Augmented &augmented_;
        linalg::LinearSolver &solver_;
    };

    linalg::Inertia do_prepare(const Form &form,
                               const Blocks &blocks,
                               linalg::LinearSolver &solver,
                               Timing timing) override;
    std::span<const Real> do_assemble(const Iterate &iterate,
                                      const Values &values,
                                      std::span<const Real> hessian,
                                      Delta delta,
                                      Delta kept) override;
    const linalg::Report &do_factor(linalg::LinearSolver &solver,
                                    std::span<const Real> matrix,
                                    Timing timing,
                                    const Deadline *deadline) override;
    void do_aim(Delta kept) override;
    std::optional<linalg::Refinement> do_solve(const Residuals &residuals,
                                               const Leeway::Grant *leeway,
                                               Real mu,
                                               linalg::LinearSolver &solver,
                                               Iterate &direction,
                                               Timing timing) override;
    std::optional<linalg::Refinement> do_refine(const Residuals &residuals,
                                                const Leeway::Grant *leeway,
                                                Real mu,
                                                linalg::LinearSolver &solver,
                                                Iterate &direction,
                                                Timing timing) override;
    void do_invert(linalg::LinearSolver &solver, Iterate &direction, Timing timing) override;

    void build_system(const Form &form, const Blocks &blocks);
    void shift(std::span<Real> matrix, Delta delta) const;

    newton::Scaling scaling_;
    newton::Refiner refiner_;
    newton::Slacks slacks_;
    Counts counts_{};
    linalg::Pattern pattern_{0, {0}, {}};
    Slots slots_;
    std::vector<std::int8_t> signs_;
    std::vector<Real> values_;
    std::vector<Real> unshifted_;
    Delta kept_{};
    linalg::Block right_{0, 1};
    bool unchanged_ = false;
};

}
