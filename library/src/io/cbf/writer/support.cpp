#include "io/cbf/writer/support.hpp"

#include "core/numbers.hpp"
#include "io/utils/refuse.hpp"
#include "model/model.hpp"

#include <cstddef>
#include <string_view>

namespace biyos::cbf
{

namespace
{

void check_objectives(const Model &model)
{
    if (model.n_objectives() > 1)
    {
        refuse_part(kFormat, "objective", 1, "a second objective");
    }
    if (model.n_objectives() == 1)
    {
        check_weight(kFormat, model, 0);
    }
}

void check_function(const Model &model, Index function)
{
    if (!model.quadratic_terms(function, function + 1).empty())
    {
        refuse_part(kFormat, "function", function, "quadratic terms");
    }
    if (model.roots(function, function + 1).front() != kNoRoot)
    {
        refuse_part(kFormat, "function", function, "an expression");
    }
}

void check_functions(const Model &model)
{
    for (const Objective &objective : model.objectives(0, model.n_objectives()))
    {
        check_function(model, objective.function);
    }
    for (const Constraint &constraint : model.constraints(0, model.n_constraints()))
    {
        check_function(model, constraint.function);
    }
    for (const Index function : model.cone_functions(0, model.n_cones()))
    {
        check_function(model, function);
    }
}

std::string_view kind_text(VariableKind kind) noexcept
{
    switch (kind)
    {
    case VariableKind::Continuous:
    case VariableKind::Binary:
    case VariableKind::Integer:
        break;
    case VariableKind::SemiContinuous:
        return "a semi-continuous variable";
    case VariableKind::SemiInteger:
        return "a semi-integer variable";
    }
    return "";
}

void check_kinds(const Model &model)
{
    for (Index k = 0; k < model.n_variables(); ++k)
    {
        const std::string_view text = kind_text(model.variable(k).kind);
        if (!text.empty())
        {
            refuse_part(kFormat, "variable", k, text);
        }
    }
}

void check_cones(const Model &model)
{
    const auto kinds = model.cone_kinds(0, model.n_cones());
    for (std::size_t k = 0; k < kinds.size(); ++k)
    {
        if (kinds[k] == ConeKind::Semidefinite)
        {
            refuse_part(kFormat, "cone", to_index(k), "a semidefinite cone");
        }
    }
}

}

void check_support(const Model &model)
{
    check_objectives(model);
    check_functions(model);
    if (model.n_callbacks() > 0)
    {
        refuse_part(kFormat, "callback", 0, "callbacks");
    }
    check_absent(kFormat, model, Family::Indicator, "indicators");
    check_absent(kFormat, model, Family::SpecialOrderedSet, "special ordered sets");
    check_absent(kFormat, model, Family::Complement, "complements");
    check_kinds(model);
    check_cones(model);
}

}
