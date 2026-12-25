#include "relax/components.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/factor/factor.hpp"
#include "relax/module.hpp"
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

std::vector<QuadraticTerm> nonzero(std::span<const QuadraticTerm> terms)
{
    std::vector<QuadraticTerm> held;
    std::ranges::remove_copy_if(terms, std::back_inserter(held), vanishes);
    return held;
}

}

Components::Components(Index variables,
                       linalg::LinearSolver &solver,
                       Timing timing,
                       const Deadline *deadline)
    : nodes_(to_size(variables)), solver_(solver), timing_(timing), deadline_(deadline)
{
}

Curvature Components::curvature(std::span<const QuadraticTerm> terms)
{
    const Curvature whole = quadratic_curvature(terms, solver_, timing_, deadline_);
    if (whole != Curvature::Unknown)
    {
        return whole;
    }
    Terms held = nonzero(terms);
    connect(held);
    const Curvature expected = common_of(held);
    if (expected == Curvature::Unknown || held.empty())
    {
        return expected;
    }
    const Groups groups = untested(held, terms.size());
    if (groups.empty())
    {
        return Curvature::Unknown;
    }
    const auto proved = [this, expected](std::span<const QuadraticTerm> component)
    { return proves(component, expected); };
    const Timer timer = timed(groups);
    return std::ranges::all_of(groups, proved) ? expected : Curvature::Unknown;
}

Split Components::split(std::span<const QuadraticTerm> terms)
{
    const Terms held = nonzero(terms);
    connect(held);
    prove(held, Curvature::Convex);
    prove(held, Curvature::Concave);
    return {
        .convex = where(held, &Node::proved, Curvature::Convex),
        .concave = where(held, &Node::proved, Curvature::Concave),
        .others = where(held, &Node::proved, Curvature::Unknown),
    };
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
        if (term.row == term.column)
        {
            nodes_[to_size(term.row)].expected =
                curvature_of(term.coefficient > 0.0, term.coefficient < 0.0);
        }
    }
    for (const QuadraticTerm &term : terms)
    {
        Curvature &expected = component_of(term).expected;
        expected = common(expected, nodes_[to_size(term.row)].expected);
        expected = common(expected, nodes_[to_size(term.column)].expected);
    }
}

Curvature Components::common_of(std::span<const QuadraticTerm> terms) noexcept
{
    Curvature curvature = Curvature::Affine;
    for (const QuadraticTerm &term : terms)
    {
        curvature = common(curvature, component_of(term).expected);
    }
    return curvature;
}

Components::Terms Components::where(std::span<const QuadraticTerm> terms,
                                    Curvature Node::*field,
                                    Curvature curvature)
{
    Terms found;
    for (const QuadraticTerm &term : terms)
    {
        if (component_of(term).*field == curvature)
        {
            found.push_back(term);
        }
    }
    return found;
}

Components::Groups Components::grouped(Terms &terms)
{
    const auto root = [this](const QuadraticTerm &term) { return root_of(term.row); };
    std::ranges::stable_sort(terms, {}, root);
    Groups groups;
    std::span<const QuadraticTerm> rest(terms);
    while (!rest.empty())
    {
        const auto end = std::ranges::upper_bound(rest, root(rest.front()), {}, root);
        const auto size = static_cast<std::size_t>(end - rest.begin());
        groups.push_back(rest.first(size));
        rest = rest.subspan(size);
    }
    return groups;
}

Components::Groups Components::untested(Terms &terms, std::size_t tested)
{
    Groups groups = grouped(terms);
    if (groups.size() == 1 && terms.size() == tested)
    {
        groups.clear();
    }
    return groups;
}

Timer Components::timed(const Groups &groups) const
{
    return {timing_.stream, timing_.tree, kModule, "components", Batch{.items = groups.size()}};
}

bool Components::proves(std::span<const QuadraticTerm> terms, Curvature curvature)
{
    return quadratic_curvature(terms, solver_, timing_, deadline_) == curvature;
}

void Components::mark(std::span<const QuadraticTerm> terms, Curvature proved) noexcept
{
    for (const QuadraticTerm &term : terms)
    {
        component_of(term).proved = proved;
    }
}

void Components::prove(std::span<const QuadraticTerm> terms, Curvature curvature)
{
    Terms whole = where(terms, &Node::expected, curvature);
    if (proves(whole, curvature))
    {
        mark(whole, curvature);
        return;
    }
    const Groups groups = untested(whole, whole.size());
    if (groups.empty())
    {
        return;
    }
    const Timer timer = timed(groups);
    for (const std::span<const QuadraticTerm> component : groups)
    {
        if (proves(component, curvature))
        {
            mark(component, curvature);
        }
    }
}

}
