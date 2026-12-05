#include "ipm/hessian/exact.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"

#include <span>

namespace biyos::ipm
{

void Exact::do_evaluate(Form &form,
                        const Iterate &iterate,
                        const Values &,
                        std::span<const Real> weights,
                        std::span<Real> out,
                        Timing timing)
{
    form.hessian(iterate.x, 1.0, weights, out, timing);
}

}
