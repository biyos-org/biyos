#include "solver/nlp/point.hpp"

#include "core/numbers.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

std::vector<Real> lagrangian(ipm::Problem &problem,
                             std::span<const Real> x,
                             std::span<const Real> rows)
{
    const linalg::Columns &pattern = problem.jacobian_pattern();
    std::vector<Real> jacobian(to_size(pattern.entries()));
    std::vector<Real> gradient(x.size());
    std::vector<Real> product(x.size());
    problem.jacobian(x, jacobian);
    problem.gradient(x, gradient);
    linalg::multiply_transposed(pattern, jacobian, rows, product);
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        gradient[j] -= product[j];
    }
    return gradient;
}

void clamp_into(const ipm::Box &box, std::span<Real> x) noexcept
{
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        x[j] = (std::max)((std::min)(x[j], box.upper[j]), box.lower[j]);
    }
}

Point point_of(const ipm::Form &form, ipm::Problem &problem, const ipm::Iterate &iterate)
{
    Point point{.x = std::vector<Real>(form.original().variables.own.size()),
                .rows = iterate.lambda,
                .bounds = {}};
    form.expand(iterate.x, point.x);
    clamp_into(form.original().variables.box, point.x);
    point.bounds = lagrangian(problem, point.x, point.rows);
    std::vector<Real> x(iterate.x.size(), 0.0);
    std::vector<Real> s(iterate.s.size(), 0.0);
    ipm::Blocks(form).subtract_transposed(iterate.w, x, s);
    const std::span<const Index> members = form.layout().variables.members;
    for (std::size_t k = 0; k < members.size(); ++k)
    {
        point.bounds[to_size(members[k])] = -x[k];
    }
    return point;
}

}
