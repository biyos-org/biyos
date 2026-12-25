#include "derivatives.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "solver/nlp/build/problem.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace biyos::test
{

using solver::nlp::Problem;

using Reals = std::vector<Real>;

Reals gradient_of(Problem &problem, const Reals &x)
{
    Reals g(x.size());
    problem.gradient(x, g);
    return g;
}

Reals rows_of(Problem &problem, const Reals &x)
{
    Reals values(static_cast<std::size_t>(problem.shape().rows));
    problem.rows(x, values);
    return values;
}

namespace
{

constexpr Real kStep = 1e-6;
constexpr Real kDifference = 1e-6;

Reals moved(const Reals &x, std::size_t j, Real step)
{
    Reals y = x;
    y[j] += step;
    return y;
}

Reals lagrangian_of(Problem &problem, const Reals &x, Real weight, const Reals &weights)
{
    Reals jacobian(static_cast<std::size_t>(problem.jacobian_pattern().entries()));
    problem.jacobian(x, jacobian);
    Reals product(x.size());
    biyos::linalg::multiply_transposed(problem.jacobian_pattern(), jacobian, weights, product);
    const Reals g = gradient_of(problem, x);
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        product[j] += weight * g[j];
    }
    return product;
}

}

void expect_gradient(Problem &problem, const Reals &x)
{
    const Reals g = gradient_of(problem, x);
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        const Real ahead = problem.objective(moved(x, j, kStep));
        const Real behind = problem.objective(moved(x, j, -kStep));
        EXPECT_NEAR(g[j], (ahead - behind) / (2.0 * kStep), kDifference) << "variable " << j;
    }
}

void expect_jacobian(Problem &problem, const Reals &x)
{
    const biyos::linalg::Columns &pattern = problem.jacobian_pattern();
    Reals values(static_cast<std::size_t>(pattern.entries()));
    problem.jacobian(x, values);
    for (Index j = 0; j < pattern.width(); ++j)
    {
        const auto at = static_cast<std::size_t>(j);
        const Reals ahead = rows_of(problem, moved(x, at, kStep));
        const Reals behind = rows_of(problem, moved(x, at, -kStep));
        for (Offset p = pattern.starts()[at]; p < pattern.starts()[at + 1]; ++p)
        {
            const auto row = static_cast<std::size_t>(pattern.rows()[static_cast<std::size_t>(p)]);
            const Real difference = (ahead[row] - behind[row]) / (2.0 * kStep);
            EXPECT_NEAR(values[static_cast<std::size_t>(p)], difference, kDifference)
                << "row " << row << " column " << j;
        }
    }
}

void expect_hessian(Problem &problem, const Reals &x, Real weight, const Reals &weights)
{
    const biyos::linalg::Pattern &pattern = problem.hessian_pattern();
    Reals values(static_cast<std::size_t>(pattern.entries()));
    problem.hessian(x, weight, weights, values);
    for (Index j = 0; j < pattern.size(); ++j)
    {
        const auto at = static_cast<std::size_t>(j);
        const Reals ahead = lagrangian_of(problem, moved(x, at, kStep), weight, weights);
        const Reals behind = lagrangian_of(problem, moved(x, at, -kStep), weight, weights);
        for (Offset p = pattern.starts()[at]; p < pattern.starts()[at + 1]; ++p)
        {
            const auto row = static_cast<std::size_t>(pattern.rows()[static_cast<std::size_t>(p)]);
            const Real difference = (ahead[row] - behind[row]) / (2.0 * kStep);
            EXPECT_NEAR(values[static_cast<std::size_t>(p)], difference, kDifference)
                << "row " << row << " column " << j;
        }
    }
}

void expect_derivatives(Problem &problem, const Reals &x, const Reals &weights)
{
    expect_gradient(problem, x);
    expect_jacobian(problem, x);
    expect_hessian(problem, x, 0.5, weights);
}

}
