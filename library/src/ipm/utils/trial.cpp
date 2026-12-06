#include "ipm/utils/trial.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"

#include <cstddef>
#include <numeric>
#include <span>
#include <vector>

namespace biyos::ipm
{

namespace
{

void advance(std::span<const Real> from,
             std::span<const Real> along,
             Real alpha,
             std::span<Real> to) noexcept
{
    for (std::size_t i = 0; i < to.size(); ++i)
    {
        to[i] = from[i] + alpha * along[i];
    }
}

}

Line::Line(Form &form, const Blocks &blocks, const Violation &violation, Point point, Timing timing)
    : form_(form), blocks_(blocks), violation_(violation), point_(point), timing_(timing),
      values_{.objective = 0.0,
              .gradient = {},
              .rows = std::vector<Real>(to_size(form.counts().rows)),
              .jacobian = {}},
      x_(to_size(form.counts().variables)), s_(to_size(form.counts().slacks)),
      u_(to_size(blocks.size())), du_(u_.size()), primal_(values_.rows.size())
{
}

Measures Line::current()
{
    const Iterate &iterate = point_.iterate;
    return measures_of(iterate.x, iterate.s, point_.values.objective, point_.residuals.primal);
}

Slope Line::slope()
{
    const Iterate &iterate = point_.iterate;
    const Iterate &direction = point_.direction;
    const std::vector<Real> &gradient = point_.values.gradient;
    blocks_.select(iterate.x, iterate.s, u_);
    blocks_.apply(direction.x, direction.s, du_);
    return {.objective =
                std::inner_product(gradient.begin(), gradient.end(), direction.x.begin(), 0.0),
            .barrier = blocks_.slope(u_, du_)};
}

Measures Line::at(Real alpha)
{
    advance(point_.iterate.x, point_.direction.x, alpha, x_);
    advance(point_.iterate.s, point_.direction.s, alpha, s_);
    form_.values_at(x_, values_, timing_);
    primal(form_, values_.rows, s_, primal_);
    return measures_of(x_, s_, values_.objective, primal_);
}

Measures Line::measures_of(std::span<const Real> x,
                           std::span<const Real> s,
                           Real objective,
                           std::span<const Real> residual)
{
    blocks_.select(x, s, u_);
    return {.theta = violation_.norm(residual),
            .objective = objective,
            .barrier = blocks_.barrier(u_)};
}

}
