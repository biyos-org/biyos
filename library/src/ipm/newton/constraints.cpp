#include "ipm/newton/constraints.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/image.hpp"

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
}

void Constraints::load(std::span<const Real> jacobian)
{
    std::ranges::copy(jacobian, values_.begin());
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
    for (std::size_t k = 0; k < members_.size(); ++k)
    {
        r[to_size(members_[k])] += xs[width() + k];
    }
}

void Constraints::transposed(std::span<const Real> lambda, std::span<Real> xs) const noexcept
{
    const std::span<Real> x = xs.first(width());
    linalg::multiply_transposed(jacobian_, values_, lambda, x);
    std::ranges::transform(x, x.begin(), std::negate<>());
    for (std::size_t k = 0; k < members_.size(); ++k)
    {
        xs[width() + k] = lambda[to_size(members_[k])];
    }
}

void Constraints::apply(std::span<const Real> x, const linalg::Image &y) const noexcept
{
    const std::size_t primal = width() + members_.size();
    const std::span<const Real> lambda = x.subspan(primal);
    const linalg::Image rows = y.from(primal);
    linalg::multiply_both(jacobian_, values_, x, lambda, rows, y);
    std::ranges::transform(y.values, y.values.begin(), std::negate<>());
    for (std::size_t k = 0; k < members_.size(); ++k)
    {
        const std::size_t slack = width() + k;
        const std::size_t row = to_size(members_[k]);
        rows.add(row, x[slack]);
        y.set(slack, {.value = lambda[row], .magnitude = std::abs(lambda[row])});
    }
}

std::size_t Constraints::width() const noexcept
{
    return to_size(jacobian_.width());
}

}
