#include "ipm/form/residuals.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/gaps.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::ipm
{

namespace
{

struct Gap
{
    Side side;
    std::span<Real> out;
};

using Gaps = std::array<Gap, 4>;

Parts parts_of(Counts counts)
{
    return {.x = std::vector<Real>(to_size(counts.variables)),
            .s = std::vector<Real>(to_size(counts.slacks))};
}

void add_bounds(const Indices &finite,
                std::span<const Real> lower,
                std::span<const Real> upper,
                std::span<Real> out) noexcept
{
    for (const Index k : finite.lower)
    {
        out[to_size(k)] -= lower[to_size(k)];
    }
    for (const Index k : finite.upper)
    {
        out[to_size(k)] += upper[to_size(k)];
    }
}

void dual_x(const Form &form, const Values &values, const Iterate &iterate, std::span<Real> out)
{
    linalg::multiply_transposed(form.jacobian_pattern(), values.jacobian, iterate.lambda, out);
    for (std::size_t j = 0; j < out.size(); ++j)
    {
        out[j] = values.gradient[j] - out[j];
    }
    add_bounds(form.finite().x, iterate.zl, iterate.zu, out);
}

void dual_s(const Form &form, const Iterate &iterate, std::span<Real> out)
{
    const std::span<const Index> members = form.layout().rows.members;
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        out[k] = iterate.lambda[to_size(members[k])];
    }
    add_bounds(form.finite().s, iterate.vl, iterate.vu, out);
}

void primal(const Form &form, const Values &values, const Iterate &iterate, std::span<Real> out)
{
    expand(form.layout().rows, iterate.s, form.original().rows.box.lower, out);
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = values.rows[i] - out[i];
    }
}

Gaps gaps_of(const Form &form, const Iterate &iterate, Parts &lower, Parts &upper) noexcept
{
    const Relaxed &relaxed = form.relaxed();
    const Finite &finite = form.finite();
    return {{{{iterate.x, relaxed.x.lower, iterate.zl, finite.x.lower, 1.0}, lower.x},
             {{iterate.x, relaxed.x.upper, iterate.zu, finite.x.upper, -1.0}, upper.x},
             {{iterate.s, relaxed.s.lower, iterate.vl, finite.s.lower, 1.0}, lower.s},
             {{iterate.s, relaxed.s.upper, iterate.vu, finite.s.upper, -1.0}, upper.s}}};
}

void complement(const Gaps &table, Real mu) noexcept
{
    for (const Gap &gap : table)
    {
        gaps(gap.side, mu, gap.out);
    }
}

}

Residuals::Residuals(Counts counts)
    : dual(parts_of(counts)), primal(to_size(counts.rows)), lower(parts_of(counts)),
      upper(parts_of(counts))
{
}

void measure(const Form &form,
             const Values &values,
             const Iterate &iterate,
             Real mu,
             Residuals &residuals,
             Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "residuals");
    dual_x(form, values, iterate, residuals.dual.x);
    dual_s(form, iterate, residuals.dual.s);
    primal(form, values, iterate, residuals.primal);
    complement(gaps_of(form, iterate, residuals.lower, residuals.upper), mu);
}

}
