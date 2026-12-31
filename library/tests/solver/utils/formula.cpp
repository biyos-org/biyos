#include "formula.hpp"

#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "model/model.hpp"
#include "models.hpp"

#include <array>
#include <initializer_list>
#include <span>
#include <vector>

namespace biyos::test
{

Offset constant(Model &model, Real value)
{
    return model.add_node(BIYOS_OP_CONST, {}, std::array{value});
}

Offset unary(Model &model, int operation, Offset child)
{
    return model.add_node(operation, std::array{child}, {});
}

Offset power(Model &model, Offset child, Real exponent)
{
    return model.add_node(BIYOS_OP_CPOW, std::array{child}, std::array{exponent});
}

Offset combined(Model &model, int operation, std::initializer_list<Offset> children)
{
    return model.add_node(operation, children, {});
}

Offset affine(Model &model,
              Real constant,
              std::initializer_list<Offset> children,
              std::initializer_list<Real> weights)
{
    std::vector<Real> values{constant};
    values.insert(values.end(), weights);
    return model.add_node(BIYOS_OP_SUM, children, values);
}

Model formula_model(const std::vector<Variable> &variables,
                    std::initializer_list<Formula> formulas,
                    std::span<const Constraint> rows)
{
    Model model;
    model.add_variables(variables);
    std::vector<Offset> x;
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        x.push_back(model.add_variable_node(j));
    }
    model.add_functions(std::vector<Real>(formulas.size()),
                        std::vector<Offset>(formulas.size() + 1),
                        {});
    Index function = 0;
    for (const Formula formula : formulas)
    {
        model.attach_expressions(std::array{function}, std::array{formula(model, x)});
        ++function;
    }
    model.add_constraints(rows);
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

}
