#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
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
    Augmented(std::unique_ptr<linalg::Refining> refining, linalg::Refining::Settings settings);

  private:
    struct Slots
    {
        std::vector<Offset> hessian;
        std::vector<Offset> jacobian;
        std::vector<Offset> members;
        std::vector<Offset> scaling;
        std::vector<Offset> diagonal;
    };

    linalg::Inertia do_prepare(const Form &form,
                               const Blocks &blocks,
                               linalg::LinearSolver &solver,
                               Timing timing) override;
    std::span<const Real> do_assemble(const Iterate &iterate,
                                      const Values &values,
                                      std::span<const Real> hessian,
                                      Delta delta) override;
    std::optional<linalg::Refinement> do_solve(const Residuals &residuals,
                                               Real mu,
                                               linalg::LinearSolver &solver,
                                               Iterate &direction,
                                               Timing timing) override;
    std::optional<linalg::Refinement> do_refine(const Residuals &residuals,
                                                Real mu,
                                                linalg::LinearSolver &solver,
                                                Iterate &direction,
                                                Timing timing) override;

    void scale(const Iterate &iterate);
    void fill(const Residuals &residuals, Real mu);
    linalg::Refinement refined(linalg::LinearSolver &solver, Iterate &direction, Timing timing);
    void recover(Iterate &direction);
    void load(const Iterate &direction);
    void store(Iterate &direction) const;
    std::span<Real> sigma(Index block) noexcept;

    std::unique_ptr<linalg::Refining> refining_;
    linalg::Refining::Settings settings_;
    const Blocks *blocks_ = nullptr;
    Counts counts_{};
    linalg::Pattern pattern_{0, {0}, {}};
    Slots slots_;
    std::vector<Real> weights_;
    std::vector<Index> sigma_starts_;
    std::vector<std::int8_t> signs_;
    std::vector<Real> values_;
    std::vector<Real> factored_;
    std::vector<Real> sigma_;
    std::vector<Real> u_;
    std::vector<Real> w_;
    std::vector<Real> right_;
    std::vector<Real> du_;
    linalg::Block rhs_{0, 1};
    linalg::Block solution_{0, 1};
};

}
