#include "solver/nlp/point.hpp"

#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::solver::nlp
{

void clamp_into(const ipm::Bounds &bounds, std::span<Real> x) noexcept
{
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        x[j] = (std::max)((std::min)(x[j], bounds.upper[j]), bounds.lower[j]);
    }
}

namespace
{

void place_into(std::span<const Index> members,
                std::span<const Real> values,
                std::span<Real> full) noexcept
{
    for (std::size_t k = 0; k < members.size(); ++k)
    {
        full[to_size(members[k])] = values[k];
    }
}

}

Expansion::Expansion(const ipm::Form &form, Presolved &presolved)
    : form_(form), presolved_(presolved), blocks_(form), lagrangian_(presolved),
      point_{.x = std::vector<Real>(form.original().variables.own.size()),
             .rows = std::vector<Real>(to_size(presolved.original().rows)),
             .bounds = std::vector<Real>(form.original().variables.own.size())},
      rows_(ipm::entries_of(form.original().rows)), lambda_(to_size(form.counts().rows)),
      x_(to_size(form.counts().variables)), s_(to_size(form.counts().slacks))
{
}

Point &Expansion::point_of(const ipm::Iterate &iterate)
{
    blocks_.multiply_transposed(iterate.w, x_, s_);
    std::ranges::copy(iterate.lambda, lambda_.begin());
    place_into(form_.layout().rows.members, s_, lambda_);
    form_.expand(iterate.x, point_.x);
    return filled(lagrangian_.residual(point_.x, lambda_));
}

Point &Expansion::ray_of(const ipm::Iterate &iterate)
{
    blocks_.multiply_transposed(iterate.w, x_, s_);
    stopping::supported(rows_, iterate.lambda, lambda_);
    form_.expand(iterate.x, point_.x);
    return filled(lagrangian_.weighted(point_.x, {.objective = 0.0, .rows = lambda_}));
}

Point &Expansion::filled(std::span<const Real> slopes)
{
    presolved_.scatter(lambda_, point_.rows);
    std::ranges::copy(slopes, point_.bounds.begin());
    place_into(form_.layout().variables.members, x_, point_.bounds);
    return point_;
}

}
