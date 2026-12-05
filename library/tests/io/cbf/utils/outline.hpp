#pragma once

#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace biyos::test
{

inline std::string function_text(const Model &model, Index function)
{
    std::string text = text_of(model.constant(function));
    for (const LinearTerm &term : model.linear_terms(function, function + 1))
    {
        text += " " + text_of(term.coefficient) + "*x" + text_of(term.variable);
    }
    return text;
}

inline std::string cone_text(const Model &model, Index cone)
{
    std::string text = "cone " + text_of(static_cast<int>(model.cone_kinds(cone, cone + 1)[0]));
    for (const Real parameter : model.cone_parameters(cone, cone + 1))
    {
        text += " " + text_of(parameter);
    }
    for (const Index function : model.cone_functions(cone, cone + 1))
    {
        text += " | " + function_text(model, function);
    }
    return text;
}

inline std::vector<std::string> outline(const Model &model)
{
    std::vector<std::string> lines;
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Variable &variable = model.variable(j);
        lines.push_back("x" + text_of(j) + " " + text_of(static_cast<int>(variable.kind)) + " " +
                        text_of(variable.lower) + " " + text_of(variable.upper));
    }
    for (const Constraint &constraint : model.constraints(0, model.n_constraints()))
    {
        lines.push_back("row " + text_of(constraint.lower) + " " + text_of(constraint.upper) +
                        " | " + function_text(model, constraint.function));
    }
    for (Index cone = 0; cone < model.n_cones(); ++cone)
    {
        lines.push_back(cone_text(model, cone));
    }
    for (const Objective &objective : model.objectives(0, model.n_objectives()))
    {
        lines.push_back("goal " + text_of(static_cast<int>(objective.sense)) + " | " +
                        function_text(model, objective.function));
    }
    std::ranges::sort(lines);
    return lines;
}

}
