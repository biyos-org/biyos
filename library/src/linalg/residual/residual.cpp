#include "linalg/residual/residual.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/inverse.hpp"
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
    : residual_(size, 1), magnitude_(to_size(size)), norms_(to_size(size))
{
}

Index Residual::size() const noexcept
{
    return residual_.rows();
}

void Residual::weigh(const Operator &a)
{
    std::ranges::fill(magnitude_, 1.0);
    a.apply(magnitude_, {.values = residual_.column(0), .magnitudes = norms_});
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
    a.apply(x, {.values = r, .magnitudes = magnitude_});
    for (std::size_t i = 0; i < r.size(); ++i)
    {
        r[i] = b[i] - r[i];
    }
    largest_ = norm_of(x);
    return backward_of({
        .residual = r,
        .magnitude = magnitude_,
        .b = b,
        .norms = norms_,
        .x_norm = largest_,
    });
}

void Residual::correct(const Inverse &inverse, std::span<Real> x, Timing timing)
{
    inverse.solve(residual_, timing);
    const std::span<const Real> r = residual_.column(0);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        x[i] += r[i];
    }
}

std::span<const Real> Residual::values() const noexcept
{
    return residual_.column(0);
}

void Residual::scales(std::span<const Real> b, std::span<Real> out) const noexcept
{
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        const Real terms = magnitude_[i] + std::abs(b[i]);
        const Real spread = norms_[i] * largest_;
        const Real other = spread > 0.0 ? spread : 1.0;
        out[i] = terms > 0.0 ? terms : other;
    }
}

}
