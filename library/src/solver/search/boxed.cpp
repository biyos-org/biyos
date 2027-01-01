#include "solver/search/boxed.hpp"

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::search
{

Boxed::Boxed(ipm::Problem &problem, ipm::Bounds box) : problem_(problem), box_(box) {}

ipm::Shape Boxed::shape() const
{
    return problem_.shape();
}

ipm::Bounds Boxed::variable_bounds() const
{
    return box_;
}

ipm::Bounds Boxed::row_bounds() const
{
    return problem_.row_bounds();
}

ipm::MultiplierStarts Boxed::multiplier_starts() const
{
    return problem_.multiplier_starts();
}

const linalg::Columns &Boxed::jacobian_pattern() const
{
    return problem_.jacobian_pattern();
}

const linalg::Pattern &Boxed::hessian_pattern() const
{
    return problem_.hessian_pattern();
}

Real Boxed::objective(std::span<const Real> x)
{
    return problem_.objective(x);
}

void Boxed::gradient(std::span<const Real> x, std::span<Real> g)
{
    problem_.gradient(x, g);
}

void Boxed::rows(std::span<const Real> x, std::span<Real> values)
{
    problem_.rows(x, values);
}

Real Boxed::trial(std::span<const Real> x, std::span<Real> values)
{
    return problem_.trial(x, values);
}

void Boxed::jacobian(std::span<const Real> x, std::span<Real> values)
{
    problem_.jacobian(x, values);
}

void Boxed::hessian(std::span<const Real> x,
                    Real weight,
                    std::span<const Real> weights,
                    std::span<Real> values)
{
    problem_.hessian(x, weight, weights, values);
}

bool Boxed::weighted() const
{
    return problem_.weighted();
}

bool Boxed::reweight(const ipm::Standing &at, std::span<const Real> x)
{
    return problem_.reweight(at, x);
}

void Boxed::follow(const ipm::Bounds &box) noexcept
{
    problem_.follow(box);
}

std::vector<ipm::Extent> Boxed::extents(const ipm::Bounds &box) const
{
    return problem_.extents(box);
}

std::optional<Real> Boxed::restoration_scale(std::span<const Real> x) const
{
    return problem_.restoration_scale(x);
}

bool Boxed::linear() const
{
    return problem_.linear();
}

bool Boxed::affine() const
{
    return problem_.affine();
}

}
