#include "relax/extended/columns.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "expr/forms/terms.hpp"

#include <algorithm>
#include <span>
#include <utility>
#include <vector>

namespace biyos::relax
{

namespace
{

Bits key_of(const Pair &pair) noexcept
{
    return static_cast<Bits>(pair.row) << 32 | static_cast<Bits>(pair.column);
}

Real &slot_of(Form &form, Index variable)
{
    if (variable == kUnit)
    {
        return form.constant;
    }
    if (form.terms.empty() || form.terms.back().variable != variable)
    {
        form.terms.push_back({.variable = variable, .coefficient = 0.0});
    }
    return form.terms.back().coefficient;
}

bool vanishes(const LinearTerm &term) noexcept
{
    return is_zero(term.coefficient);
}

}

Columns::Columns(Index users) noexcept : users_(users) {}

Index Columns::users() const noexcept
{
    return users_;
}

Index Columns::size() const noexcept
{
    return users_ + to_index(definitions_.size());
}

std::span<const Definition> Columns::definitions() const noexcept
{
    return definitions_;
}

const Definition &Columns::definition(Index column) const noexcept
{
    return definitions_[to_size(column - users_)];
}

Index Columns::product(Index left, Index right)
{
    if (left == kUnit || right == kUnit)
    {
        return left == kUnit ? right : left;
    }
    const Pair pair{.row = (std::min)(left, right), .column = (std::max)(left, right)};
    const Bits key = key_of(pair);
    const auto found = products_.find(key);
    if (found != products_.end())
    {
        return found->second;
    }
    const Index column = define(pair);
    products_.emplace(key, column);
    return column;
}

LinearTerm Columns::scaled(LinearTerm term, Real factor)
{
    if (exact_product(term.coefficient, factor))
    {
        return {.variable = term.variable, .coefficient = term.coefficient * factor};
    }
    return {.variable = alias(term), .coefficient = factor};
}

LinearTerm Columns::named(Form form)
{
    if (form.terms.empty())
    {
        return {.variable = kUnit, .coefficient = form.constant};
    }
    if (form.terms.size() == 1 && is_zero(form.constant))
    {
        return form.terms.front();
    }
    return {.variable = define(std::move(form)), .coefficient = 1.0};
}

Form Columns::gathered(std::vector<LinearTerm> terms)
{
    std::ranges::stable_sort(terms, {}, &LinearTerm::variable);
    Form form;
    std::vector<LinearTerm> rest;
    for (const LinearTerm &term : terms)
    {
        Real &sum = slot_of(form, term.variable);
        if (exact_sum(sum, term.coefficient))
        {
            sum += term.coefficient;
            continue;
        }
        rest.push_back({.variable = alias(term), .coefficient = 1.0});
    }
    std::erase_if(form.terms, vanishes);
    form.terms.insert(form.terms.end(), rest.begin(), rest.end());
    return form;
}

Index Columns::define(Definition definition)
{
    const Index column = size();
    if (column == kLargestIndex)
    {
        throw Error(ErrorKind::NoMemory, "relaxation", "no column index left");
    }
    definitions_.push_back(std::move(definition));
    return column;
}

Index Columns::alias(LinearTerm term)
{
    if (term.variable == kUnit)
    {
        return define(Form{.constant = term.coefficient, .terms = {}});
    }
    return define(Form{.constant = 0.0, .terms = {term}});
}

}
