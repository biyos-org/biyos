#include "ipm/newton/constraints.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "linalg/sparse/columns.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <span>

namespace biyos::ipm::newton
{

void Constraints::prepare(const Form &form)
{
    jacobian_ = form.jacobian_pattern();
    members_ = form.layout().rows.members;
    values_.assign(to_size(jacobian_.entries()), 0.0);
    absolute_.assign(values_.size(), 0.0);
}

void Constraints::load(std::span<const Real> jacobian)
{
    std::ranges::copy(jacobian, values_.begin());
    std::ranges::transform(jacobian, absolute_.begin(), [](Real value) { return std::abs(value); });
}

const linalg::Columns &Constraints::jacobian() const noexcept
{
    return jacobian_;
}

std::span<const Index> Constraints::members() const noexcept
{
    return members_;
}

std::span<const Real> Constraints::values() const noexcept
{
    return values_;
}

void Constraints::product(std::span<const Real> xs, std::span<Real> r) const noexcept
{
    linalg::multiply(jacobian_, values_, xs.first(width()), r);
    std::ranges::transform(r, r.begin(), std::negate<>());
    add_slacks(xs, r);
}

void Constraints::product_abs(std::span<const Real> xs, std::span<Real> r) const noexcept
{
    linalg::multiply(jacobian_, absolute_, xs.first(width()), r);
    add_slacks(xs, r);
}

void Constraints::transposed(std::span<const Real> lambda, std::span<Real> xs) const noexcept
{
    const std::span<Real> x = xs.first(width());
    linalg::multiply_transposed(jacobian_, values_, lambda, x);
    std::ranges::transform(x, x.begin(), std::negate<>());
    copy_slacks(lambda, xs);
}

void Constraints::transposed_abs(std::span<const Real> lambda, std::span<Real> xs) const noexcept
{
    linalg::multiply_transposed(jacobian_, absolute_, lambda, xs.first(width()));
    copy_slacks(lambda, xs);
}

std::size_t Constraints::width() const noexcept
{
    return to_size(jacobian_.width());
}

void Constraints::add_slacks(std::span<const Real> xs, std::span<Real> r) const noexcept
{
    for (std::size_t k = 0; k < members_.size(); ++k)
    {
        r[to_size(members_[k])] += xs[width() + k];
    }
}

void Constraints::copy_slacks(std::span<const Real> lambda, std::span<Real> xs) const noexcept
{
    for (std::size_t k = 0; k < members_.size(); ++k)
    {
        xs[width() + k] = lambda[to_size(members_[k])];
    }
}

}
