#include "ipm/form/iterate.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "linalg/vector/axpy.hpp"

namespace biyos::ipm
{

using linalg::axpy;

Iterate::Iterate(Counts counts, Index duals)
    : x(to_size(counts.variables)), s(to_size(counts.slacks)), lambda(to_size(counts.rows)),
      w(to_size(duals))
{
}

void move(Iterate &iterate, const Iterate &direction, Stride stride) noexcept
{
    axpy(stride.primal, direction.x, iterate.x);
    axpy(stride.primal, direction.s, iterate.s);
    axpy(stride.rows, direction.lambda, iterate.lambda);
    axpy(stride.bounds, direction.w, iterate.w);
}

}
