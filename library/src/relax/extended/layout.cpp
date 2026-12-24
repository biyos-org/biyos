#include "relax/extended/layout.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/factor/factor.hpp"
#include "model/model.hpp"
#include "relax/extended/columns.hpp"
#include "relax/extended/components.hpp"
#include "relax/extended/products.hpp"
#include "relax/extended/scope.hpp"
#include "relax/prover.hpp"

#include <algorithm>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace biyos::relax
{

namespace
{

constexpr Sides kLowerSide{.lower = true, .upper = false};
constexpr Sides kUpperSide{.lower = false, .upper = true};
constexpr Sides kBothSides{.lower = true, .upper = true};

constexpr Slots kSquareSlots{.factors = {0, 0}, .result = 1};
constexpr Slots kPairSlots{.factors = {0, 1}, .result = 2};

bool curved(const Split &split) noexcept
{
    return !split.convex.empty() || !split.concave.empty();
}

void mark(const Form &form, Sides sides, std::span<Sides> needs) noexcept
{
    for (const LinearTerm &term : form.terms)
    {
        Sides &need = needs[to_size(term.variable)];
        const bool rises = term.coefficient > 0.0;
        need.lower = need.lower || (rises ? sides.upper : sides.lower);
        need.upper = need.upper || (rises ? sides.lower : sides.upper);
    }
}

Block square_block(Sides sides, Index first) noexcept
{
    Block block{.end = first, .slots = kSquareSlots};
    if (sides.lower)
    {
        block.curve = block.end++;
    }
    if (sides.upper)
    {
        block.secant = block.end++;
    }
    return block;
}

Block pair_block(Sides sides, Index first) noexcept
{
    Block block{.end = first, .slots = kPairSlots};
    if (sides.lower)
    {
        block.below = {block.end, block.end + 1};
        block.end += 2;
    }
    if (sides.upper)
    {
        block.above = {block.end, block.end + 1};
        block.end += 2;
    }
    return block;
}

Block placed(const Product &product, Index first) noexcept
{
    return is_square(product) ? square_block(product.sides, first)
                              : pair_block(product.sides, first);
}

bool is_form(const Definition &definition) noexcept
{
    return std::holds_alternative<Form>(definition);
}

std::vector<Product> number(const Columns &columns, std::span<const Sides> needs, Offset row)
{
    std::vector<Product> products;
    for (Index column = columns.users(); column < columns.size(); ++column)
    {
        if (const Pair *pair = std::get_if<Pair>(&columns.definition(column)))
        {
            products.push_back({.row = pair->row,
                                .column = pair->column,
                                .result = column,
                                .sides = needs[to_size(column)],
                                .first = static_cast<Index>(row)});
            row += rows_of(products.back());
        }
    }
    if (row > kLargestIndex)
    {
        throw Error(ErrorKind::NoMemory, "relaxation", "no row index left");
    }
    return products;
}

class Lifter
{
  public:
    Lifter(const Model &model,
           linalg::LinearSolver &solver,
           Timing timing,
           const Deadline *deadline)
        : model_(model), columns_(model.n_variables()),
          products_(model, used_functions(model), columns_),
          components_(model.n_variables(), solver, timing, deadline),
          splits_(to_size(model.n_functions())), held_(to_size(model.n_constraints()))
    {
    }

    Layout run();

  private:
    const Split &split_of(Index function);
    void lift(std::span<const QuadraticTerm> terms, std::vector<LinearTerm> &lifted);
    Line whole(Index source, Index function, Sides sides);
    Line bent(Index source, Index function, Sides sides);
    Index add_row(Line line);
    void add_constraint(Index constraint);
    void add_objective(Index objective);
    std::vector<Sides> needs() const;

    const Model &model_;
    Columns columns_;
    Products products_;
    Components components_;
    std::vector<std::optional<Split>> splits_;
    std::vector<Line> rows_;
    std::vector<Line> objectives_;
    std::vector<Held> held_;
};

const Split &Lifter::split_of(Index function)
{
    std::optional<Split> &split = splits_[to_size(function)];
    if (!split)
    {
        split = components_.split(model_.quadratic_terms(function, function + 1));
    }
    return *split;
}

void Lifter::lift(std::span<const QuadraticTerm> terms, std::vector<LinearTerm> &lifted)
{
    for (const QuadraticTerm &term : terms)
    {
        if (!is_zero(term.coefficient))
        {
            const Index column = columns_.product(term.row, term.column);
            lifted.push_back({.variable = column, .coefficient = term.coefficient});
        }
    }
}

Line Lifter::whole(Index source, Index function, Sides sides)
{
    std::vector<LinearTerm> terms = products_.terms_of(function);
    lift(model_.quadratic_terms(function, function + 1), terms);
    return {.source = source,
            .sides = sides,
            .kept = {},
            .form = columns_.gathered(std::move(terms))};
}

Line Lifter::bent(Index source, Index function, Sides sides)
{
    const Split &split = split_of(function);
    std::vector<LinearTerm> terms = products_.terms_of(function);
    lift(sides.upper ? split.concave : split.convex, terms);
    lift(split.others, terms);
    return {.source = source,
            .sides = sides,
            .kept = sides.upper ? split.convex : split.concave,
            .form = columns_.gathered(std::move(terms))};
}

Index Lifter::add_row(Line line)
{
    rows_.push_back(std::move(line));
    return to_index(rows_.size() - 1);
}

void Lifter::add_constraint(Index constraint)
{
    const auto [function, lower, upper] = model_.constraint(constraint);
    const Sides sides{.lower = bounded(lower), .upper = bounded(upper)};
    Held &held = held_[to_size(constraint)];
    if (!sides.lower && !sides.upper)
    {
        return;
    }
    if (pinned(lower, upper) || (sides.lower && sides.upper && !curved(split_of(function))))
    {
        held.lower = add_row(whole(constraint, function, sides));
        held.upper = held.lower;
        return;
    }
    if (sides.lower)
    {
        held.lower = add_row(bent(constraint, function, kLowerSide));
    }
    if (sides.upper)
    {
        held.upper = add_row(bent(constraint, function, kUpperSide));
    }
}

void Lifter::add_objective(Index objective)
{
    const Objective &held = model_.objective(objective);
    const bool rises = held.sense == ObjectiveSense::Minimize;
    objectives_.push_back(bent(objective, held.function, rises ? kUpperSide : kLowerSide));
}

std::vector<Sides> Lifter::needs() const
{
    std::vector<Sides> needs(to_size(columns_.size()));
    for (const std::vector<Line> *lines : {&rows_, &objectives_})
    {
        for (const Line &line : *lines)
        {
            mark(line.form, line.sides, needs);
        }
    }
    for (const Definition &definition : columns_.definitions())
    {
        if (const Form *form = std::get_if<Form>(&definition))
        {
            mark(*form, kBothSides, needs);
        }
    }
    return needs;
}

Layout Lifter::run()
{
    for (Index i = 0; i < model_.n_constraints(); ++i)
    {
        add_constraint(i);
    }
    for (Index k = 0; k < model_.n_objectives(); ++k)
    {
        add_objective(k);
    }
    const Offset n_forms = std::ranges::count_if(columns_.definitions(), is_form);
    const Offset first = to_offset(rows_.size()) + n_forms;
    std::vector<Product> products = number(columns_, needs(), first);
    return {.columns = std::move(columns_),
            .rows = std::move(rows_),
            .objectives = std::move(objectives_),
            .held = std::move(held_),
            .products = std::move(products)};
}

}

bool is_square(const Product &product) noexcept
{
    return product.row == product.column;
}

Block block_of(const Product &product) noexcept
{
    return placed(product, product.first);
}

Index rows_of(const Product &product) noexcept
{
    return placed(product, 0).end;
}

Layout layout_of(const Model &model,
                 linalg::LinearSolver &solver,
                 Timing timing,
                 const Deadline *deadline)
{
    return Lifter(model, solver, timing, deadline).run();
}

}
