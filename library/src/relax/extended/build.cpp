#include "relax/extended/build.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "relax/extended/columns.hpp"
#include "relax/extended/layout.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace biyos::relax
{

namespace
{

template <class Term> struct Part
{
    std::vector<Offset> starts{0};
    std::vector<Term> terms;

    void add(std::span<const Term> added)
    {
        terms.insert(terms.end(), added.begin(), added.end());
        starts.push_back(to_offset(terms.size()));
    }
};

struct Draft
{
    std::vector<Real> constants;
    Part<LinearTerm> linear;
    Part<QuadraticTerm> quadratic;
    std::vector<Constraint> constraints;

    Index add_function(const Form &form, std::span<const QuadraticTerm> kept);
    void add_row(const Form &form, std::span<const QuadraticTerm> kept, Real lower, Real upper);
    void add_curve(const Product &square);
    void add_vacant(const Product &product, const Slots &slots);
};

Index Draft::add_function(const Form &form, std::span<const QuadraticTerm> kept)
{
    constants.push_back(form.constant);
    linear.add(form.terms);
    quadratic.add(kept);
    return to_index(constants.size() - 1);
}

void Draft::add_row(const Form &form, std::span<const QuadraticTerm> kept, Real lower, Real upper)
{
    const Index function = add_function(form, kept);
    constraints.push_back({.function = function, .lower = lower, .upper = upper});
}

void Draft::add_curve(const Product &square)
{
    const std::array kept{
        QuadraticTerm{.row = square.row, .column = square.row, .coefficient = 1.0}};
    const LinearTerm result{.variable = square.result, .coefficient = -1.0};
    add_row({.constant = 0.0, .terms = {result}}, kept, -kInfinity, 0.0);
}

void Draft::add_vacant(const Product &product, const Slots &slots)
{
    std::vector<LinearTerm> terms(to_size(slots.result) + 1);
    terms[to_size(slots.factors[0])] = {.variable = product.row, .coefficient = 0.0};
    terms[to_size(slots.factors[1])] = {.variable = product.column, .coefficient = 0.0};
    terms[to_size(slots.result)] = {.variable = product.result, .coefficient = 1.0};
    add_row({.constant = 0.0, .terms = std::move(terms)}, {}, -kInfinity, kInfinity);
}

void add_lines(Draft &draft, const Model &user, std::span<const Line> rows)
{
    for (const Line &row : rows)
    {
        const Constraint &own = user.constraint(row.source);
        const Real lower = row.sides.lower ? own.lower : -kInfinity;
        const Real upper = row.sides.upper ? own.upper : kInfinity;
        draft.add_row(row.form, row.kept, lower, upper);
    }
}

void add_definitions(Draft &draft, const Columns &columns)
{
    for (Index column = columns.users(); column < columns.size(); ++column)
    {
        if (const Form *form = std::get_if<Form>(&columns.definition(column)))
        {
            Form row = *form;
            row.terms.push_back({.variable = column, .coefficient = -1.0});
            draft.add_row(row, {}, 0.0, 0.0);
        }
    }
}

void add_envelopes(Draft &draft, std::span<const Product> products)
{
    for (const Product &product : products)
    {
        const Block block = block_of(product);
        for (Index row = product.first; row < block.end; ++row)
        {
            if (row == block.curve)
            {
                draft.add_curve(product);
            }
            else
            {
                draft.add_vacant(product, block.slots);
            }
        }
    }
}

std::vector<Objective> add_objectives(Draft &draft, const Model &user, std::span<const Line> lines)
{
    std::vector<Objective> objectives;
    for (const Line &line : lines)
    {
        Objective objective = user.objective(line.source);
        objective.function = draft.add_function(line.form, line.kept);
        objectives.push_back(objective);
    }
    return objectives;
}

std::vector<Variable> variables_of(const Model &user, Index size)
{
    std::vector<Variable> variables(to_size(size), widest(VariableKind::Continuous));
    for (Index j = 0; j < user.n_variables(); ++j)
    {
        variables[to_size(j)].lower = user.variable(j).lower;
        variables[to_size(j)].upper = user.variable(j).upper;
    }
    return variables;
}

std::vector<Index> first_indices(Index n)
{
    std::vector<Index> indices(to_size(n));
    std::iota(indices.begin(), indices.end(), Index{0});
    return indices;
}

std::vector<Index> sources_of(std::span<const Line> rows)
{
    std::vector<Index> sources;
    for (const Line &row : rows)
    {
        sources.push_back(row.source);
    }
    return sources;
}

struct Settings
{
    std::vector<Index> indices;
    std::vector<Real> values;

    void add(std::size_t index, Real value)
    {
        if (!std::isnan(value))
        {
            indices.push_back(to_index(index));
            values.push_back(value);
        }
    }
};

void copy_tolerances(Model &model, const Model &user, Family family, std::span<const Index> sources)
{
    Settings absolute;
    Settings relative;
    for (std::size_t k = 0; k < sources.size(); ++k)
    {
        const Tolerance own = user.tolerance_of(family, sources[k]);
        absolute.add(k, own.absolute);
        relative.add(k, own.relative);
    }
    model.set_tolerances(family, absolute.indices, absolute.values, {});
    model.set_tolerances(family, relative.indices, {}, relative.values);
}

}

Model model_of(const Model &user, const Layout &layout)
{
    Draft draft;
    add_lines(draft, user, layout.rows);
    add_definitions(draft, layout.columns);
    add_envelopes(draft, layout.products);
    const std::vector<Objective> objectives = add_objectives(draft, user, layout.objectives);
    Model model;
    model.add_variables(variables_of(user, layout.columns.size()));
    model.add_functions(draft.constants, draft.linear.starts, std::move(draft.linear.terms));
    model.add_quadratic_terms(first_indices(model.n_functions()),
                              draft.quadratic.starts,
                              std::move(draft.quadratic.terms));
    model.add_constraints(draft.constraints);
    model.add_objectives(objectives);
    copy_tolerances(model, user, Family::Variable, first_indices(user.n_variables()));
    copy_tolerances(model, user, Family::Constraint, sources_of(layout.rows));
    return model;
}

}
