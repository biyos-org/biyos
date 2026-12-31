#include "core/basis/status.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"

namespace biyos::basis
{

Status nearest(Real lower, Real upper, Real value) noexcept
{
    if (pinned(lower, upper))
    {
        return Status::Lower;
    }
    if (!bounded(lower))
    {
        return bounded(upper) ? Status::Upper : Status::Zero;
    }
    return upper - value < value - lower ? Status::Upper : Status::Lower;
}

}
