#include "solver/nlp/refuse.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/text/text.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "model/evaluation/callbacks.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::solver::nlp
{

namespace
{

constexpr Index kNobody = -1;

struct Absent
{
    Family family;
    std::string_view part;
};

constexpr std::array kAbsent{
    Absent{.family = Family::Cone, .part = "cones"},
    Absent{.family = Family::SpecialOrderedSet, .part = "special ordered sets"},
    Absent{.family = Family::Indicator, .part = "indicators"},
};

[[noreturn]] void unsupported(std::string_view noun, Index index, std::string_view part)
{
    throw Error(ErrorKind::Unsupported,
                item(noun, index),
                "the interior point cannot solve " + std::string(part));
}

std::string_view kind_text(VariableKind kind) noexcept
{
    switch (kind)
    {
    case VariableKind::Continuous:
        return "";
    case VariableKind::Binary:
        return "a binary variable";
    case VariableKind::Integer:
        return "an integer variable";
    case VariableKind::SemiContinuous:
        return "a semi-continuous variable";
    case VariableKind::SemiInteger:
        return "a semi-integer variable";
    }
    return "";
}

void check_objectives(const Model &model)
{
    if (model.n_objectives() > 1)
    {
        unsupported(noun_of(Family::Objective), 1, "more than one objective");
    }
}

bool accepted(VariableKind kind) noexcept
{
    switch (kind)
    {
    case VariableKind::Continuous:
    case VariableKind::Binary:
    case VariableKind::Integer:
        return true;
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        return false;
    }
    return false;
}

void check_kinds(const Model &model)
{
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const VariableKind kind = model.variable(j).kind;
        if (!accepted(kind))
        {
            unsupported(noun_of(Family::Variable), j, kind_text(kind));
        }
    }
}

void check_mixed(const Model &model)
{
    if (model.n_complements() == 0)
    {
        return;
    }
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const VariableKind kind = model.variable(j).kind;
        if (discrete(kind))
        {
            unsupported(noun_of(Family::Variable),
                        j,
                        std::string(kind_text(kind)) + " beside complements");
        }
    }
}

void check_absent(const Model &model)
{
    for (const Absent &absent : kAbsent)
    {
        if (model.n_of(absent.family) > 0)
        {
            unsupported(noun_of(absent.family), 0, absent.part);
        }
    }
}

void own(const Model &model, Index function, std::vector<Index> &owners)
{
    const Offset root = model.roots(function, function + 1).front();
    if (root != kNoRoot && owners[to_size(root)] == kNobody)
    {
        owners[to_size(root)] = function;
    }
}

std::vector<Index> owners_of(const Model &model)
{
    std::vector<Index> owners(to_size(model.graph().size()), kNobody);
    for (Index q = 0; q < model.n_objectives(); ++q)
    {
        own(model, model.objective(q).function, owners);
    }
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        own(model, model.constraint(i).function, owners);
    }
    for (Index k = 0; k < model.n_complements(); ++k)
    {
        const Complement &record = model.complement(k);
        own(model, record.function, owners);
        own(model, record.multiplier, owners);
    }
    return owners;
}

void check_piecewise(const Model &model)
{
    const Graph &graph = model.graph();
    std::vector<Index> owners = owners_of(model);
    for (Offset node = graph.size() - 1; node >= 0; --node)
    {
        const Index owner = owners[to_size(node)];
        if (owner == kNobody)
        {
            continue;
        }
        if (graph.op(node) == Operator::PiecewiseLinear)
        {
            unsupported(noun_of(Family::Function), owner, "a piecewise linear function");
        }
        for (const Offset child : graph.children(node))
        {
            if (owners[to_size(child)] == kNobody)
            {
                owners[to_size(child)] = owner;
            }
        }
    }
}

}

void check_model(const Model &model)
{
    check_objectives(model);
    check_absent(model);
    check_kinds(model);
    check_mixed(model);
    check_piecewise(model);
    evaluation::require(model, evaluation::Part::Hessian);
}

void check_start(const Model &model, std::span<const Real> start)
{
    if (start.size() != to_size(model.n_variables()))
    {
        throw Error(ErrorKind::InvalidArgument,
                    "start",
                    text_of(to_index(start.size())) + " values for " +
                        text_of(model.n_variables()) + " variables");
    }
    const std::size_t bad = first_nonfinite(start);
    if (bad < start.size())
    {
        refuse(noun_of(Family::Variable),
               to_index(bad),
               "start " + std::string(value_fault(start[bad])));
    }
}

}
