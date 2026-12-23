#include "model/utils/linear.hpp"

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <functional>
#include <span>
#include <vector>

namespace biyos
{

namespace
{

bool continuous(const Variable &variable) noexcept
{
    return variable.kind == VariableKind::Continuous;
}

bool unrooted(Offset root) noexcept
{
    return root == kNoRoot;
}

bool rows_only(const Model &model) noexcept
{
    return model.n_cones() == 0 && model.n_complements() == 0 && model.n_indicators() == 0 &&
           model.n_special_ordered_sets() == 0;
}

}

std::vector<bool> covered_functions(const Model &model)
{
    std::vector<bool> covered(to_size(model.n_functions()), false);
    for (Index k = 0; k < model.n_callbacks(); ++k)
    {
        for (const Index function : model.callback(k).covered)
        {
            covered[to_size(function)] = true;
        }
    }
    return covered;
}

std::vector<bool> quadratic_functions(const Model &model)
{
    const Index functions = model.n_functions();
    const std::span<const Offset> roots = model.roots(0, functions);
    const std::vector<bool> covered = covered_functions(model);
    std::vector<bool> quadratic(to_size(functions));
    for (Index i = 0; i < functions; ++i)
    {
        quadratic[to_size(i)] = unrooted(roots[to_size(i)]) && !covered[to_size(i)];
    }
    return quadratic;
}

std::vector<bool> affine_functions(const Model &model)
{
    std::vector<bool> affine = quadratic_functions(model);
    for (Index i = 0; i < model.n_functions(); ++i)
    {
        affine[to_size(i)] = affine[to_size(i)] && model.quadratic_terms(i, i + 1).empty();
    }
    return affine;
}

bool linear(const Model &model)
{
    return rows_only(model) && std::ranges::all_of(affine_functions(model), std::identity{}) &&
           std::ranges::all_of(model.variables(0, model.n_variables()), continuous);
}

}
