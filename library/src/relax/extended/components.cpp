#include "relax/extended/components.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/factor/factor.hpp"
#include "relax/quadratic.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <span>
#include <utility>
#include <vector>

namespace biyos::relax
{

namespace
{

bool vanishes(const QuadraticTerm &term) noexcept
{
    return is_zero(term.coefficient);
}

}

Components::Components(Index variables,
                       linalg::LinearSolver &solver,
                       Timing timing,
                       const Deadline *deadline)
    : nodes_(to_size(variables)), solver_(solver), timing_(timing), deadline_(deadline)
{
}

Split Components::split(std::span<const QuadraticTerm> terms)
{
    Terms held;
    std::ranges::remove_copy_if(terms, std::back_inserter(held), vanishes);
    connect(held);
    Split result{
        .convex = part(held, Curvature::Convex),
        .concave = part(held, Curvature::Concave),
        .others = {},
    };
    for (const QuadraticTerm &term : held)
    {
        if (!component_of(term).kept)
        {
            result.others.push_back(term);
        }
    }
    return result;
}

Index Components::root_of(Index variable) noexcept
{
    while (nodes_[to_size(variable)].parent != variable)
    {
        Index &parent = nodes_[to_size(variable)].parent;
        parent = nodes_[to_size(parent)].parent;
        variable = parent;
    }
    return variable;
}

Components::Node &Components::component_of(const QuadraticTerm &term) noexcept
{
    return nodes_[to_size(root_of(term.row))];
}

void Components::connect(std::span<const QuadraticTerm> terms) noexcept
{
    for (const QuadraticTerm &term : terms)
    {
        nodes_[to_size(term.row)] = {.parent = term.row};
        nodes_[to_size(term.column)] = {.parent = term.column};
    }
    for (const QuadraticTerm &term : terms)
    {
        nodes_[to_size(root_of(term.row))].parent = root_of(term.column);
    }
    for (const QuadraticTerm &term : terms)
    {
        if (term.row == term.column)
        {
            Node &component = component_of(term);
            component.rises = component.rises || term.coefficient > 0.0;
            component.falls = component.falls || term.coefficient < 0.0;
        }
    }
}

bool Components::proves(std::span<const QuadraticTerm> terms, Curvature curvature)
{
    return quadratic_curvature(terms, solver_, timing_, deadline_) == curvature;
}

void Components::keep(std::span<const QuadraticTerm> terms, bool kept) noexcept
{
    for (const QuadraticTerm &term : terms)
    {
        component_of(term).kept = kept;
    }
}

Components::Terms Components::kept_of(std::span<const QuadraticTerm> terms)
{
    Terms kept;
    for (const QuadraticTerm &term : terms)
    {
        if (component_of(term).kept)
        {
            kept.push_back(term);
        }
    }
    return kept;
}

Components::Terms Components::candidates(std::span<const QuadraticTerm> terms, Curvature curvature)
{
    Terms found;
    for (const QuadraticTerm &term : terms)
    {
        const Node &component = component_of(term);
        const bool wanted = curvature == Curvature::Convex ? component.rises : component.falls;
        if (wanted && component.rises != component.falls)
        {
            found.push_back(term);
        }
    }
    return found;
}

void Components::test_apart(Terms terms, Curvature curvature)
{
    const auto root = [this](const QuadraticTerm &term) { return root_of(term.row); };
    std::ranges::stable_sort(terms, {}, root);
    std::span<const QuadraticTerm> rest(terms);
    while (!rest.empty())
    {
        const auto end = std::ranges::upper_bound(rest, root(rest.front()), {}, root);
        const auto size = static_cast<std::size_t>(end - rest.begin());
        const std::span<const QuadraticTerm> component = rest.first(size);
        keep(component, size < terms.size() && proves(component, curvature));
        rest = rest.subspan(size);
    }
}

Components::Terms Components::part(std::span<const QuadraticTerm> terms, Curvature curvature)
{
    Terms whole = candidates(terms, curvature);
    if (proves(whole, curvature))
    {
        keep(whole, true);
        return whole;
    }
    test_apart(whole, curvature);
    Terms kept = kept_of(whole);
    if (kept.size() < whole.size() && proves(kept, curvature))
    {
        return kept;
    }
    keep(whole, false);
    return {};
}

}
