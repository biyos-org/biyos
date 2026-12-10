#include "ipm/newton/refiner.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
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
    refining_->prepare(size, 1);
}

std::optional<linalg::Refinement> Refiner::solve(const Residuals &residuals,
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
    return refined(matrix, inverse, direction, timing);
}

std::optional<linalg::Refinement> Refiner::refine(const Residuals &residuals,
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
    return refined(matrix, inverse, direction, timing);
}

linalg::Refinement Refiner::refined(const linalg::Operator &matrix,
                                    const linalg::Inverse &inverse,
                                    Iterate &direction,
                                    Timing timing)
{
    const linalg::Refinement refinement =
        refining_->refine(matrix, inverse, rhs_, solution_, settings_, timing).front();
    unstack(solution_.column(0), direction);
    scaling_->recover(direction);
    return refinement;
}

}
