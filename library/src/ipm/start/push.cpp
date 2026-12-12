#include "ipm/start/push.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"

#include <span>

namespace biyos::ipm
{

void Push::do_point(const Form &form, std::span<Real> x) const noexcept
{
    push(form, x);
}

void Push::do_complete(const Form &form, const Values &, Iterate &iterate) const noexcept
{
    push(form, iterate);
}

}
