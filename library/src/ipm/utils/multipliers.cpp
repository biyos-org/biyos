#include "ipm/utils/multipliers.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>

namespace biyos::ipm
{

namespace
{

constexpr Delta kShift{.w = 1.0, .c = 0.0};

}

Multipliers::Multipliers(const Form &form,
                         const Blocks &blocks,
                         Kkt &kkt,
                         const Correction &correction)
    : form_(form), blocks_(blocks), kkt_(kkt), correction_(correction),
      unscaled_(form.counts(), blocks.size()), direction_(form.counts(), blocks.size()),
      residuals_(form.counts(), blocks.size()),
      hessian_(to_size(form.hessian_pattern().entries()), 0.0)
{
}

void Multipliers::estimate(const Values &values, Iterate &iterate, Timing timing)
{
    if (iterate.lambda.empty())
    {
        return;
    }
    const Timer timer(timing.stream, timing.tree, "ipm", "multipliers");
    if (solved(values, iterate, timing))
    {
        std::ranges::copy(direction_.lambda, iterate.lambda.begin());
    }
}

bool Multipliers::solved(const Values &values, const Iterate &iterate, Timing timing)
{
    std::ranges::copy(iterate.x, unscaled_.x.begin());
    std::ranges::copy(iterate.s, unscaled_.s.begin());
    std::ranges::copy(iterate.w, unscaled_.w.begin());
    measure(form_, blocks_, values, unscaled_, 0.0, residuals_, timing);
    std::ranges::fill(residuals_.primal, 0.0);
    std::ranges::fill(unscaled_.w, 0.0);
    if (!kkt_.assemble(unscaled_, values, hessian_, kShift, kShift, timing) ||
        !correction_.accepts(kkt_.factor(timing), kkt_.expected()) ||
        !kkt_.solve(residuals_, 0.0, direction_, timing).refinement)
    {
        return false;
    }
    return linalg::infinity_norm(direction_.lambda) <= kLargest;
}

}
