#include "linalg/residual/residual.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

Real norm_of(std::span<const Real> x) noexcept
{
    Real norm = 0.0;
    for (const Real v : x)
    {
        norm = (std::max)(norm, std::abs(v));
    }
    return norm;
}

}

Residual::Residual(Index size)
    : residual_(size, 1), absolute_(to_size(size)), magnitude_(to_size(size)), norms_(to_size(size))
{
}

Index Residual::size() const noexcept
{
    return residual_.rows();
}

void Residual::weigh(const Operator &a)
{
    std::ranges::fill(absolute_, 1.0);
    a.apply_abs(absolute_, norms_);
    const std::size_t row = first_nonfinite(norms_);
    if (row < norms_.size())
    {
        throw Error(ErrorKind::InvalidArgument,
                    "refining",
                    "row " + text_of(row) + " of the operator is not finite");
    }
}

Backward Residual::measure(const Operator &a, std::span<const Real> b, std::span<const Real> x)
{
    const std::span<Real> r = residual_.column(0);
    a.apply(x, r);
    for (std::size_t i = 0; i < r.size(); ++i)
    {
        r[i] = b[i] - r[i];
    }
    std::ranges::transform(x, absolute_.begin(), [](Real v) { return std::abs(v); });
    a.apply_abs(absolute_, magnitude_);
    return backward_of({
        .residual = r,
        .magnitude = magnitude_,
        .b = b,
        .norms = norms_,
        .x_norm = norm_of(x),
    });
}

void Residual::correct(LinearSolver &solver, std::span<Real> x, Timing timing)
{
    solver.solve(Part::All, residual_, timing);
    const std::span<const Real> r = residual_.column(0);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        x[i] += r[i];
    }
}

}
