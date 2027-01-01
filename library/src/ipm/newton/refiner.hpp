#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/newton/leeway.hpp"
#include "ipm/newton/scaling.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/sparse/block.hpp"

#include <memory>
#include <optional>

namespace biyos::ipm::newton
{

class Refiner
{
  public:
    Refiner(std::unique_ptr<linalg::Refining> refining, linalg::Refining::Settings settings);

    void prepare(Index size, Scaling &scaling);
    void forget() noexcept;
    bool refines() const noexcept;
    std::optional<linalg::Refinement> solve(const Residuals &residuals,
                                            const Leeway::Grant *leeway,
                                            Real mu,
                                            const linalg::Operator &matrix,
                                            const linalg::Inverse &inverse,
                                            Iterate &direction,
                                            Timing timing);
    std::optional<linalg::Refinement> refine(const Residuals &residuals,
                                             const Leeway::Grant *leeway,
                                             Real mu,
                                             const linalg::Operator &matrix,
                                             const linalg::Inverse &inverse,
                                             Iterate &direction,
                                             Timing timing);
    void invert(const linalg::Inverse &inverse, Iterate &direction, Timing timing);

  private:
    linalg::Refinement refined(const Leeway::Grant *leeway,
                               const linalg::Operator &matrix,
                               const linalg::Inverse &inverse,
                               Iterate &direction,
                               Timing timing);
    linalg::Refinement settled(const Leeway::Grant &leeway,
                               const linalg::Operator &matrix,
                               const linalg::Inverse &inverse,
                               Timing timing);

    std::unique_ptr<linalg::Refining> refining_;
    linalg::Refining::Settings settings_;
    Scaling *scaling_ = nullptr;
    linalg::Block rhs_{0, 1};
    linalg::Block solution_{0, 1};
    linalg::Block leeway_{0, 2};
};

}
