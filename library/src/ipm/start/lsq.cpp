#include "ipm/start/lsq.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/utils/multipliers.hpp"
#include "ipm/utils/prepared.hpp"

#include <span>

namespace biyos::ipm
{

void LeastSquares::do_prepare(const Form &form,
                              const Blocks &blocks,
                              Kkt &kkt,
                              const Correction &correction)
{
    multipliers_.emplace(form, blocks, kkt, correction);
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
    check_prepared(multipliers_.has_value(), "start", "complete");
    push(form, iterate);
    multipliers_->estimate(values, iterate, timing);
}

}
