#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/newton/border.hpp"
#include "ipm/newton/constraints.hpp"
#include "ipm/newton/leeway.hpp"
#include "ipm/newton/products.hpp"
#include "ipm/newton/refiner.hpp"
#include "ipm/newton/scaling.hpp"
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

class Normal final : public Kkt
{
  public:
    Normal(std::unique_ptr<linalg::Refining> refining,
           linalg::Refining::Settings settings,
           Tolerances tolerances,
           std::optional<Index> threshold);

    bool definite() const noexcept override;

  private:
    class Eliminated
    {
      public:
        explicit Eliminated(Normal &normal) noexcept;

        void solve(linalg::Block &block, Timing timing);

      private:
        Normal &normal_;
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
    bool convex() const noexcept override;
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

    void analyse(linalg::LinearSolver &solver, Timing timing);
    void load(const Iterate &iterate, const Values &values, std::span<const Real> hessian);
    bool pivot(Real w);
    void reduce(Delta delta);
    void add_slacks();
    void add_shifts(Real c);
    void eliminate(std::span<Real> y, Timing timing);

    newton::Scaling scaling_;
    newton::Refiner refiner_;
    newton::Constraints constraints_;
    newton::Border border_;
    newton::Products products_;
    Eliminated eliminated_{*this};
    linalg::LinearSolver *inner_ = nullptr;
    linalg::Pattern pattern_{0, {0}, {}};
    linalg::Report curved_;
    linalg::Report deficient_;
    std::vector<Offset> hessian_;
    std::vector<Offset> scaled_;
    std::vector<Offset> slacks_;
    std::vector<Offset> shifts_;
    std::vector<Offset> bordered_;
    std::vector<std::int8_t> signs_;
    std::vector<Real> diagonal_;
    std::vector<Real> pivots_;
    std::vector<Real> scratch_;
    std::vector<Real> values_;
    std::optional<Index> threshold_;
    Delta kept_{};
    Index negatives_ = 0;
    bool usable_ = false;
    linalg::Block reduced_{0, 1};
};

}
