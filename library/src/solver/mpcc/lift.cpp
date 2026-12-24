#include "solver/mpcc/lift.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "expr/forms/terms.hpp"
#include "ipm/form/pair.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "model/parts/attributes/records.hpp"
#include "model/utils/linear.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::mpcc
{

namespace
{

using ipm::Side;

enum class Range
{
    Lower,
    Upper,
    Box,
    Pinned,
    Free,
};

Range range_of(const Complement &record) noexcept
{
    if (pinned(record.lower, record.upper))
    {
        return Range::Pinned;
    }
    if (bounded(record.lower) && bounded(record.upper))
    {
        return Range::Box;
    }
    if (bounded(record.lower))
    {
        return Range::Lower;
    }
    return bounded(record.upper) ? Range::Upper : Range::Free;
}

class Builder
{
  public:
    Builder(Lift &lift, Index record, Band own, std::optional<Index> variable)
        : lift_(lift), record_(record), own_(own), variable_(variable)
    {
    }

    std::optional<Index> variable() const noexcept { return variable_; }

    Index row(Index function, Real value)
    {
        lift_.rows.push_back({.function = function, .lower = value, .upper = value, .own = own_});
        return lift_.prefix.rows + to_index(lift_.rows.size()) - 1;
    }

    Index column(Unit unit, Real lower, Real upper, Real start)
    {
        lift_.columns.push_back({.lower = lower, .upper = upper, .own = own_, .unit = unit});
        lift_.start.push_back(start);
        return lift_.prefix.variables + to_index(lift_.columns.size()) - 1;
    }

    void pair(Side p, Side q) { lift_.pairs.push_back({.p = p, .q = q}); }

    void link(Holder a, Index b) { lift_.links.push_back({.record = record_, .a = a, .b = b}); }

  private:
    Lift &lift_;
    Index record_;
    Band own_;
    std::optional<Index> variable_;
};

bool alike(Tolerance a, Tolerance b) noexcept
{
    return identical(a.absolute, b.absolute) && identical(a.relative, b.relative);
}

std::optional<Index> lone_variable(const Model &model,
                                   const std::vector<bool> &affine,
                                   Index function)
{
    const std::span<const LinearTerm> terms = model.linear_terms(function, function + 1);
    const bool lone = affine[to_size(function)] && identical(model.constant(function), 0.0) &&
                      terms.size() == 1 && identical(terms[0].coefficient, 1.0);
    return lone ? std::optional(terms[0].variable) : std::nullopt;
}

std::optional<Index> side_variable(const Model &model, const std::vector<bool> &affine, Index k)
{
    const Complement &record = model.complement(k);
    const std::optional<Index> j = lone_variable(model, affine, record.function);
    if (!j)
    {
        return std::nullopt;
    }
    const Variable &variable = model.variable(*j);
    const Tolerance own = model.tolerance_of(Family::Complement, k);
    const bool same = identical(variable.lower, record.lower) &&
                      identical(variable.upper, record.upper) &&
                      alike(model.tolerance_of(Family::Variable, *j), own);
    return same ? j : std::nullopt;
}

std::optional<Index> take_variable(std::optional<Index> variable, std::vector<bool> &taken)
{
    if (!variable || taken[to_size(*variable)])
    {
        return std::nullopt;
    }
    taken[to_size(*variable)] = true;
    return variable;
}

std::vector<Real> moved_inside(const Model &model, std::span<const Real> start)
{
    std::vector<Real> point;
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Variable &variable = model.variable(j);
        const Real below = (std::min)(start[to_size(j)], variable.upper);
        point.push_back((std::max)(below, variable.lower));
    }
    return point;
}

Real value_at(std::span<const Real> values, Index function)
{
    const Real value = values[to_size(function)];
    return std::isfinite(value) ? value : 0.0;
}

struct Lifted
{
    Holder holder;
    Index column = 0;
};

Lifted bounded_side(Builder &builder, const Complement &record, std::span<const Real> values)
{
    if (const std::optional<Index> variable = builder.variable())
    {
        return {.holder = {.carrier = Carrier::Variable, .index = *variable}, .column = *variable};
    }
    const Index row = builder.row(record.function, 0.0);
    const Index column = builder.column({.row = row, .coefficient = -1.0},
                                        record.lower,
                                        record.upper,
                                        value_at(values, record.function));
    return {.holder = {.carrier = Carrier::Row, .index = row}, .column = column};
}

void lift_lower(Builder &builder, const Complement &record, std::span<const Real> values)
{
    const Lifted y = bounded_side(builder, record, values);
    const Index row = builder.row(record.multiplier, 0.0);
    const Index z = builder.column({.row = row, .coefficient = -1.0},
                                   0.0,
                                   kInfinity,
                                   value_at(values, record.multiplier));
    builder.pair({.variable = y.column, .sign = 1.0, .bound = record.lower},
                 {.variable = z, .sign = 1.0, .bound = 0.0});
    builder.link(y.holder, row);
}

void lift_upper(Builder &builder, const Complement &record, std::span<const Real> values)
{
    const Lifted y = bounded_side(builder, record, values);
    const Index row = builder.row(record.multiplier, 0.0);
    const Index z = builder.column({.row = row, .coefficient = -1.0},
                                   -kInfinity,
                                   0.0,
                                   value_at(values, record.multiplier));
    builder.pair({.variable = y.column, .sign = -1.0, .bound = record.upper},
                 {.variable = z, .sign = -1.0, .bound = 0.0});
    builder.link(y.holder, row);
}

void lift_box(Builder &builder, const Complement &record, std::span<const Real> values)
{
    const Lifted y = bounded_side(builder, record, values);
    const Index row = builder.row(record.multiplier, 0.0);
    const Real b = value_at(values, record.multiplier);
    const Index up =
        builder.column({.row = row, .coefficient = -1.0}, 0.0, kInfinity, (std::max)(b, 0.0));
    const Index down =
        builder.column({.row = row, .coefficient = 1.0}, 0.0, kInfinity, (std::max)(-b, 0.0));
    builder.pair({.variable = y.column, .sign = 1.0, .bound = record.lower},
                 {.variable = up, .sign = 1.0, .bound = 0.0});
    builder.pair({.variable = y.column, .sign = -1.0, .bound = record.upper},
                 {.variable = down, .sign = 1.0, .bound = 0.0});
    builder.link(y.holder, row);
}

void lift_record(Builder &builder, const Complement &record, std::span<const Real> values)
{
    switch (range_of(record))
    {
    case Range::Lower:
        lift_lower(builder, record, values);
        return;
    case Range::Upper:
        lift_upper(builder, record, values);
        return;
    case Range::Box:
        lift_box(builder, record, values);
        return;
    case Range::Pinned:
        builder.row(record.function, record.lower);
        return;
    case Range::Free:
        builder.row(record.multiplier, 0.0);
        return;
    }
}

}

Lift lift(const Model &model,
          Evaluation &evaluation,
          const Lookup &lookup,
          std::span<const Real> start)
{
    Lift lifted{.prefix = {.variables = model.n_variables(), .rows = model.n_constraints()},
                .columns = {},
                .rows = {},
                .pairs = {},
                .links = {},
                .start = std::vector<Real>(start.begin(), start.end())};
    if (model.n_complements() == 0)
    {
        return lifted;
    }
    std::vector<Real> values(to_size(model.n_functions()));
    const std::vector<Real> point = moved_inside(model, start);
    evaluation.values(lookup, point, values, evaluation::Outputs::Unchecked);
    const std::vector<bool> affine = affine_functions(model);
    std::vector<bool> taken(to_size(model.n_variables()), false);
    for (Index k = 0; k < model.n_complements(); ++k)
    {
        const Band own = band_of(model.tolerance_of(Family::Complement, k));
        const std::optional<Index> variable = take_variable(side_variable(model, affine, k), taken);
        Builder builder(lifted, k, own, variable);
        lift_record(builder, model.complement(k), values);
    }
    return lifted;
}

}
