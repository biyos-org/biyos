#include "model/utils/linear.hpp"

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <algorithm>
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
           model.n_special_ordered_sets() == 0 && model.n_callbacks() == 0;
}

void clear_covered(const Model &model, std::vector<bool> &affine)
{
    for (Index k = 0; k < model.n_callbacks(); ++k)
    {
        for (const Index function : model.callback(k).covered)
        {
            affine[to_size(function)] = false;
        }
    }
}

bool affine(const Model &model)
{
    const Index functions = model.n_functions();
    return model.quadratic_terms(0, functions).empty() &&
           std::ranges::all_of(model.roots(0, functions), unrooted);
}

}

std::vector<bool> affine_functions(const Model &model)
{
    const Index functions = model.n_functions();
    const std::span<const Offset> roots = model.roots(0, functions);
    std::vector<bool> affine(to_size(functions));
    for (Index i = 0; i < functions; ++i)
    {
        affine[to_size(i)] = model.quadratic_terms(i, i + 1).empty() && unrooted(roots[to_size(i)]);
    }
    clear_covered(model, affine);
    return affine;
}

bool linear(const Model &model)
{
    return rows_only(model) && affine(model) &&
           std::ranges::all_of(model.variables(0, model.n_variables()), continuous);
}

}
