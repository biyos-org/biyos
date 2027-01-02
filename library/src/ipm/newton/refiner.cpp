#include "ipm/newton/refiner.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/newton/leeway.hpp"
#include "ipm/newton/scaling.hpp"
#include "ipm/newton/stacked.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

namespace biyos::ipm::newton
{

Refiner::Refiner(std::unique_ptr<linalg::Refining> refining, linalg::Refining::Settings settings)
    : refining_(std::move(refining)), settings_(settings)
{
}

void Refiner::prepare(Index size, Scaling &scaling)
{
    scaling_ = &scaling;
    rhs_ = linalg::Block(size, 1);
    solution_ = linalg::Block(size, 1);
    leeway_ = linalg::Block(size, 2);
    refining_->prepare(size, 1, settings_.cap);
}

void Refiner::forget() noexcept
{
    refining_->forget();
}

bool Refiner::refines() const noexcept
{
    return settings_.cap > 0 && refining_->refines();
}

std::optional<linalg::Refinement> Refiner::solve(const Residuals &residuals,
                                                 const Leeway::Grant *leeway,
                                                 Real mu,
                                                 const linalg::Operator &matrix,
                                                 const linalg::Inverse &inverse,
                                                 Iterate &direction,
                                                 Timing timing)
{
    right_side(residuals, mu, *scaling_, rhs_.column(0));
    if (!all_finite(rhs_.values()))
    {
        return std::nullopt;
    }
    std::ranges::copy(rhs_.values(), solution_.values().begin());
    inverse.solve(solution_, timing);
    if (!all_finite(solution_.values()))
    {
        return std::nullopt;
    }
    return refined(leeway, matrix, inverse, direction, timing);
}

std::optional<linalg::Refinement> Refiner::refine(const Residuals &residuals,
                                                  const Leeway::Grant *leeway,
                                                  Real mu,
                                                  const linalg::Operator &matrix,
                                                  const linalg::Inverse &inverse,
                                                  Iterate &direction,
                                                  Timing timing)
{
    right_side(residuals, mu, *scaling_, rhs_.column(0));
    stack(direction, solution_.column(0));
    if (!all_finite(rhs_.values()) || !all_finite(solution_.values()))
    {
        return std::nullopt;
    }
    return refined(leeway, matrix, inverse, direction, timing);
}

void Refiner::invert(const linalg::Inverse &inverse, Iterate &direction, Timing timing)
{
    stack(direction, solution_.column(0));
    inverse.solve(solution_, timing);
    unstack(solution_.column(0), direction);
}

linalg::Refinement Refiner::refined(const Leeway::Grant *leeway,
                                    const linalg::Operator &matrix,
                                    const linalg::Inverse &inverse,
                                    Iterate &direction,
                                    Timing timing)
{
    const linalg::Refinement refinement =
        leeway != nullptr
            ? settled(*leeway, matrix, inverse, timing)
            : refining_->refine(matrix, inverse, rhs_, solution_, settings_, timing).front();
    if (refinement.outcome != linalg::Refinement::Outcome::Refused)
    {
        unstack(solution_.column(0), direction);
        scaling_->recover(direction);
    }
    return refinement;
}

linalg::Refinement Refiner::settled(const Leeway::Grant &leeway,
                                    const linalg::Operator &matrix,
                                    const linalg::Inverse &inverse,
                                    Timing timing)
{
    stack(leeway.floor, leeway_.column(0));
    stack(leeway.share, leeway_.column(1));
    return refining_->settle(matrix,
                             inverse,
                             rhs_.column(0),
                             {.floor = leeway_.column(0), .share = leeway_.column(1)},
                             solution_.column(0),
                             settings_,
                             timing);
}

}
