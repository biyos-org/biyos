#include "relax/extended/scope.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::relax
{

namespace
{

constexpr int kQuadratic = 2;
constexpr int kPast = kQuadratic + 1;
constexpr int kOutside = kPast + 1;
constexpr Real kSquare = 2.0;

struct Absent
{
    Family family;
    std::string_view part;
};

constexpr std::array kAbsent{
    Absent{.family = Family::Cone, .part = "cones"},
    Absent{.family = Family::SpecialOrderedSet, .part = "special ordered sets"},
    Absent{.family = Family::Indicator, .part = "indicators"},
    Absent{.family = Family::Complement, .part = "complements"},
};

Error refused(std::string_view noun, Index index, std::string_view part)
{
    return {ErrorKind::Unsupported,
            item(noun, index),
            "the relaxation cannot hold " + std::string(part)};
}

std::optional<Error> refused_part(const Model &model)
{
    if (model.n_callbacks() > 0)
    {
        return refused("callback", 0, "callbacks");
    }
    for (const Absent &absent : kAbsent)
    {
        if (model.n_of(absent.family) > 0)
        {
            return refused(noun_of(absent.family), 0, absent.part);
        }
    }
    return std::nullopt;
}

std::string_view fault_of(const Variable &variable) noexcept
{
    switch (variable.kind)
    {
    case VariableKind::Continuous:
    case VariableKind::Binary:
    case VariableKind::Integer:
        return variable.lower > variable.upper ? "crossed bounds" : "";
    case VariableKind::SemiContinuous:
        return "a semi-continuous variable";
    case VariableKind::SemiInteger:
        return "a semi-integer variable";
    }
    return "";
}

std::optional<Error> refused_variable(const Model &model)
{
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const std::string_view fault = fault_of(model.variable(j));
        if (!fault.empty())
        {
            return refused(noun_of(Family::Variable), j, fault);
        }
    }
    return std::nullopt;
}

std::string_view fault_of(int degree) noexcept
{
    if (degree == kOutside)
    {
        return "an operator outside sums, products and squares";
    }
    return degree == kPast ? "an expression past degree two" : "";
}

int highest(std::span<const Offset> children, std::span<const int> degrees) noexcept
{
    int degree = 0;
    for (const Offset child : children)
    {
        degree = (std::max)(degree, degrees[to_size(child)]);
    }
    return degree;
}

int total(std::span<const Offset> children, std::span<const int> degrees) noexcept
{
    int degree = 0;
    for (const Offset child : children)
    {
        degree = (std::min)(kPast, degree + degrees[to_size(child)]);
    }
    return degree;
}

int degree_of(const Graph &graph, Offset node, std::span<const int> degrees)
{
    const Operator op = graph.op(node);
    const std::span<const Offset> children = graph.children(node);
    const int most = highest(children, degrees);
    const bool linear = op == Operator::Sum || op == Operator::Negation || is_identity(graph, node);
    if (op == Operator::Constant)
    {
        return 0;
    }
    if (op == Operator::Variable)
    {
        return 1;
    }
    if (most == kOutside || linear)
    {
        return most;
    }
    if (op == Operator::Product)
    {
        return total(children, degrees);
    }
    if (op == Operator::ConstantPower && identical(graph.constant(node), kSquare))
    {
        return (std::min)(kPast, 2 * most);
    }
    return kOutside;
}

std::vector<int> degrees_of(const Graph &graph)
{
    std::vector<int> degrees;
    degrees.reserve(to_size(graph.size()));
    for (Offset node = 0; node < graph.size(); ++node)
    {
        degrees.push_back(degree_of(graph, node, degrees));
    }
    return degrees;
}

std::optional<Error> refused_function(const Model &model)
{
    const std::vector<int> degrees = degrees_of(model.graph());
    for (const Index function : used_functions(model))
    {
        const Offset root = model.roots(function, function + 1).front();
        const std::string_view fault = root == kNoRoot ? "" : fault_of(degrees[to_size(root)]);
        if (!fault.empty())
        {
            return refused(noun_of(Family::Function), function, fault);
        }
    }
    return std::nullopt;
}

}

bool is_identity(const Graph &graph, Offset node)
{
    return graph.op(node) == Operator::ConstantPower && identical(graph.constant(node), 1.0);
}

std::vector<Index> used_functions(const Model &model)
{
    std::vector<Index> functions;
    for (const Objective &objective : model.objectives(0, model.n_objectives()))
    {
        functions.push_back(objective.function);
    }
    for (const Constraint &constraint : model.constraints(0, model.n_constraints()))
    {
        if (bounded(constraint.lower) || bounded(constraint.upper))
        {
            functions.push_back(constraint.function);
        }
    }
    std::ranges::sort(functions);
    const auto repeated = std::ranges::unique(functions);
    functions.erase(repeated.begin(), repeated.end());
    return functions;
}

std::optional<Error> refusal(const Model &model)
{
    if (std::optional<Error> part = refused_part(model))
    {
        return part;
    }
    if (std::optional<Error> variable = refused_variable(model))
    {
        return variable;
    }
    return refused_function(model);
}

}
