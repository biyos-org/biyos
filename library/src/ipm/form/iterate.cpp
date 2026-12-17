#include "ipm/form/iterate.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"

#include <cstddef>
#include <vector>

namespace biyos::ipm
{

Iterate::Iterate(Counts counts, Index duals)
    : x(to_size(counts.variables)), s(to_size(counts.slacks)), lambda(to_size(counts.rows)),
      w(to_size(duals))
{
}

namespace
{

void axpy(Real length, const std::vector<Real> &step, std::vector<Real> &out) noexcept
{
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] += length * step[i];
    }
}

}

void move(Iterate &iterate, const Iterate &direction, Stride stride) noexcept
{
    axpy(stride.primal, direction.x, iterate.x);
    axpy(stride.primal, direction.s, iterate.s);
    axpy(stride.rows, direction.lambda, iterate.lambda);
    axpy(stride.bounds, direction.w, iterate.w);
}

}
