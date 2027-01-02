#include "ipm/utils/refusals.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/globalize/globalize.hpp"

#include <utility>

namespace biyos::ipm
{

void Refusals::clear() noexcept
{
    *this = {};
}

bool Refusals::yield(const Refusal &refusal, Real mu) noexcept
{
    const bool eased = refusal.shift < std::exchange(shift_, refusal.shift);
    const bool paid = Tolerances::exceeds(phi_of(last_, mu), phi_of(refusal.measures, mu));
    if (paid)
    {
        last_ = refusal.measures;
    }
    return paid || eased;
}

}
