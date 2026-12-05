#include "ipm/hessian/hessian.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/utils/prepared.hpp"

#include <algorithm>
#include <functional>
#include <optional>
#include <span>

namespace biyos::ipm
{

void Hessian::prepare(Form &form)
{
    form_ = &form;
    weights_.assign(to_size(form.counts().rows), 0.0);
    out_.assign(to_size(form.hessian_pattern().entries()), 0.0);
}

std::optional<std::span<const Real>> Hessian::evaluate(const Iterate &iterate,
                                                       const Values &values,
                                                       Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "hessian");
    check_prepared(form_ != nullptr, "hessian", "evaluate");
    std::ranges::transform(iterate.lambda, weights_.begin(), std::negate<>());
    do_evaluate(*form_, iterate, values, weights_, out_, timing);
    if (!all_finite(out_))
    {
        return std::nullopt;
    }
    return out_;
}

}
