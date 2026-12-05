#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"

#include <span>
#include <string_view>

namespace biyos::ipm
{

struct Delta
{
    Real w = 0.0;
    Real c = 0.0;
};

struct Newton
{
    Delta delta;
    linalg::Inertia inertia;
    linalg::Refinement refinement;
};

class Kkt : public Brick
{
  public:
    static constexpr std::string_view kRole = "kkt";
    static constexpr Option kOption = Option::IpmKkt;

    void prepare(const Form &form,
                 const Blocks &blocks,
                 linalg::LinearSolver &solver,
                 Timing timing);
    const linalg::Report &assemble(const Iterate &iterate,
                                   const Values &values,
                                   std::span<const Real> hessian,
                                   Real mu,
                                   Delta delta,
                                   Timing timing);
    Newton solve(const Residuals &residuals, Iterate &direction, Timing timing);
    linalg::Inertia expected() const noexcept;

  private:
    virtual linalg::Inertia do_prepare(const Form &form,
                                       const Blocks &blocks,
                                       linalg::LinearSolver &solver,
                                       Timing timing) = 0;
    virtual std::span<const Real> do_assemble(const Iterate &iterate,
                                              const Values &values,
                                              std::span<const Real> hessian,
                                              Real mu,
                                              Delta delta) = 0;
    virtual linalg::Refinement do_solve(const Residuals &residuals,
                                        linalg::LinearSolver &solver,
                                        Iterate &direction,
                                        Timing timing) = 0;

    linalg::LinearSolver *solver_ = nullptr;
    linalg::Inertia expected_{};
    Newton newton_{};
};

}
