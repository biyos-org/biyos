#include "ipm/start/lsq.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/utils/prepared.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <span>

namespace biyos::ipm
{

namespace
{

constexpr Delta kShift{.w = 1.0, .c = 0.0};

}

void LeastSquares::do_prepare(const Form &form,
                              const Blocks &blocks,
                              Kkt &kkt,
                              const Correction &correction)
{
    blocks_ = &blocks;
    kkt_ = &kkt;
    correction_ = &correction;
    unscaled_ = Iterate(form.counts(), blocks.size());
    direction_ = Iterate(form.counts(), blocks.size());
    residuals_ = Residuals(form.counts(), blocks.size());
    hessian_.assign(to_size(form.hessian_pattern().entries()), 0.0);
}

void LeastSquares::do_point(const Form &form, std::span<Real> x) const noexcept
{
    push(form, x);
}

void LeastSquares::do_complete(const Form &form,
                               const Values &values,
                               Iterate &iterate,
                               Timing timing)
{
    check_prepared(kkt_ != nullptr, "start", "complete");
    if (iterate.lambda.empty())
    {
        return;
    }
    const Timer timer(timing.stream, timing.tree, "ipm", "multipliers");
    std::ranges::fill(iterate.lambda, 0.0);
    if (estimated(form, values, iterate, timing))
    {
        std::ranges::copy(direction_.lambda, iterate.lambda.begin());
    }
}

bool LeastSquares::estimated(const Form &form,
                             const Values &values,
                             const Iterate &iterate,
                             Timing timing)
{
    measure(form, *blocks_, values, iterate, 0.0, residuals_, timing);
    std::ranges::fill(residuals_.primal, 0.0);
    std::ranges::copy(iterate.x, unscaled_.x.begin());
    std::ranges::copy(iterate.s, unscaled_.s.begin());
    if (!kkt_->assemble(unscaled_, values, hessian_, kShift, kShift, timing) ||
        !correction_->accepts(kkt_->factor(timing), kkt_->expected()) ||
        !kkt_->solve(residuals_, 0.0, direction_, timing).refinement)
    {
        return false;
    }
    return linalg::infinity_norm(direction_.lambda) <= kLargest;
}

}
