#include "simplex/dual/state.hpp"

#include "core/numeric/finite.hpp"
#include "linalg/sparse/columns.hpp"
#include "simplex/form/column.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace biyos::simplex::dual
{

namespace
{

Real reduced(Real cost, Sum product) noexcept
{
    product.add(-cost);
    const Noisy sum = product.charged();
    return std::abs(sum.value) <= sum.noise ? 0.0 : -sum.value;
}

}

State::State(const Form &form)
    : form_(form), point_{.x = std::vector<Real>(form.bounds.lower.size(), 0.0),
                          .y = std::vector<Real>(form.constants.size(), 0.0),
                          .d = std::vector<Real>(form.bounds.lower.size(), 0.0)},
      work_(form.constants.size(), 0.0), errors_(form.constants.size(), 0.0),
      travels_(form.constants.size(), 0.0)
{
}

Next State::price(const Costs &costs, const Basis &basis, Factor &factor)
{
    const std::span<const Index> header = basis.header();
    for (std::size_t i = 0; i < header.size(); ++i)
    {
        point_.y[i] = costs.cost(header[i]);
    }
    const Next next = factor.solve_transposed(point_.y);
    if (next != Next::Continue)
    {
        return next;
    }
    for (std::size_t j = 0; j < point_.d.size(); ++j)
    {
        const Index variable = to_index(j);
        const Sum product = dot_column(form_.columns, variable, point_.y);
        point_.d[j] = reduced(costs.cost(variable), product);
    }
    for (const Index j : header)
    {
        point_.d[to_size(j)] = 0.0;
    }
    std::ranges::transform(point_.y, travels_.begin(), [](Real value) { return std::abs(value); });
    slides_ = 0;
    return all_finite(point_.d) ? Next::Continue : Next::Reject;
}

Next State::settle(const Stage &stage, const Basis &basis, Factor &factor)
{
    const std::span<const Index> header = basis.header();
    for (const Index j : header)
    {
        point_.x[to_size(j)] = 0.0;
    }
    const std::size_t n = to_size(form_.n());
    const std::span<const Real> x = std::span(point_.x).first(n);
    linalg::multiply(form_.columns.pattern, form_.columns.values, x, work_);
    for (std::size_t i = 0; i < work_.size(); ++i)
    {
        work_[i] = point_.x[n + i] - work_[i] - stage.constants[i];
    }
    if (!all_finite(work_))
    {
        return Next::Reject;
    }
    const Next next = factor.solve(work_);
    if (next != Next::Continue)
    {
        return next;
    }
    for (std::size_t i = 0; i < header.size(); ++i)
    {
        point_.x[to_size(header[i])] = work_[i];
    }
    audit(stage.constants);
    return next;
}

void State::audit(std::span<const Real> constants) noexcept
{
    const std::size_t n = to_size(form_.n());
    for (std::size_t i = 0; i < errors_.size(); ++i)
    {
        Sum residual = dot_column(form_.rows, to_index(i), point_.x);
        residual.add(constants[i]);
        residual.add(-point_.x[n + i]);
        errors_[i] = residual.reach();
    }
}

void State::slide(std::span<const Real> direction, std::span<const Real> rho, Real length) noexcept
{
    ++slides_;
    for (std::size_t i = 0; i < rho.size(); ++i)
    {
        travels_[i] += length * std::abs(rho[i]);
    }
    for (std::size_t j = 0; j < direction.size(); ++j)
    {
        point_.d[j] += length * direction[j];
    }
}

void State::lower(std::span<const Index> header, std::span<const Real> column, Real factor) noexcept
{
    for (std::size_t i = 0; i < header.size(); ++i)
    {
        point_.x[to_size(header[i])] -= factor * column[i];
    }
}

void State::place(Index variable, Real value) noexcept
{
    point_.x[to_size(variable)] = value;
}

void State::charge(Index variable, Real value) noexcept
{
    point_.d[to_size(variable)] = value;
}

const Point &State::point() const noexcept
{
    return point_;
}

Real State::x(Index variable) const noexcept
{
    return point_.x[to_size(variable)];
}

Real State::d(Index variable) const noexcept
{
    return point_.d[to_size(variable)];
}

Real State::error(std::span<const Real> rho) const noexcept
{
    Real sum = 0.0;
    for (std::size_t i = 0; i < errors_.size(); ++i)
    {
        sum += std::abs(rho[i]) * errors_[i];
    }
    return sum;
}

Real State::noise(Real cost, Index variable) const noexcept
{
    Sum sum = dot_column(form_.columns, variable, travels_);
    sum.add(cost);
    sum.terms += slides_;
    return sum.charged().noise;
}

bool State::finite() const noexcept
{
    return all_finite(point_.x) && all_finite(point_.d);
}

Noisy State::objective(const Stage &stage) const noexcept
{
    Sum sum;
    sum.add(stage.objective);
    for (std::size_t i = 0; i < point_.y.size(); ++i)
    {
        sum.add(-point_.y[i] * stage.constants[i]);
    }
    for (std::size_t j = 0; j < point_.x.size(); ++j)
    {
        sum.add(point_.d[j] * point_.x[j]);
    }
    return sum.charged();
}

}
