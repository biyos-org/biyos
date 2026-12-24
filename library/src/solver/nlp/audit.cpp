#include "solver/nlp/audit.hpp"

#include "core/env/check.hpp"
#include "core/env/error.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/text/text.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"
#include "presolve/bounds/derive.hpp"
#include "presolve/matrix.hpp"
#include "solver/result.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace biyos::solver::nlp
{

namespace
{

using presolve::Bounds;

constexpr std::string_view kInvariant = "postsolve against presolve";

Bounds record_of(const ipm::Bounds &bounds, std::size_t k) noexcept
{
    return {.lower = bounds.lower[k], .upper = bounds.upper[k], .band = bounds.own[k]};
}

std::string interval_of(const Bounds &bounds)
{
    return "[" + text_of(bounds.lower) + ", " + text_of(bounds.upper) + "]";
}

std::string failure_of(Family family,
                       Index index,
                       Real value,
                       const Bounds &user,
                       const Bounds &derived)
{
    const std::string record = item(noun_of(family), index) + " at " + text_of(value);
    const std::string user_side = " fails " + interval_of(user);
    const std::string derived_side = " where the presolved " + interval_of(derived) + " holds";
    return record + user_side + derived_side;
}

std::size_t size_of(const Checker &checker, const ipm::Problem &problem)
{
    return checker.active(Checking::Full) ? to_size(problem.shape().rows) : 0;
}

}

Audit::Audit(ipm::Problem &problem,
             const presolve::Matrix &matrix,
             const Lookup &lookup,
             Stream stream)
    : problem_(problem), matrix_(matrix), tolerances_(lookup), checker_(stream, lookup, kSolver),
      values_(size_of(checker_, problem))
{
}

void Audit::check(std::span<const Real> x)
{
    if (!checker_.active(Checking::Full))
    {
        return;
    }
    const ipm::Bounds columns = problem_.variable_bounds();
    for (Index j = 0; j < matrix_.n_columns(); ++j)
    {
        const std::size_t k = to_size(j);
        const presolve::Column &column = matrix_.column(j);
        const Bounds user = record_of(columns, k);
        const bool admitted = presolve::admits(column.origins, x[k], user, tolerances_);
        compare(Family::Variable, j, x[k], admitted, user, column.bounds);
    }
    problem_.rows(x, values_);
    const ipm::Bounds rows = problem_.row_bounds();
    for (Index i = 0; i < matrix_.n_rows(); ++i)
    {
        const presolve::Row &row = matrix_.row(i);
        const std::size_t k = to_size(i);
        if (row.kept)
        {
            const Bounds user = record_of(rows, k);
            const bool admitted = holds(values_[k], user);
            compare(Family::Constraint, i, values_[k], admitted, user, row.bounds);
        }
    }
}

bool Audit::holds(Real value, const Bounds &bounds) const noexcept
{
    return tolerances_.satisfies(value, bounds.lower, bounds.upper, bounds.band);
}

void Audit::compare(Family family,
                    Index index,
                    Real value,
                    bool admitted,
                    const Bounds &user,
                    const Bounds &derived) const
{
    const auto held = [&] { return admitted || !holds(value, derived); };
    const auto described = [&] { return failure_of(family, index, value, user, derived); };
    const std::string_view noun = noun_of(family);
    checker_.require(Checking::Full, ErrorKind::Internal, kInvariant, noun, held, described);
}

}
