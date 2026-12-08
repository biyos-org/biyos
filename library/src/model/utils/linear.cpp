#include "model/utils/linear.hpp"

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <algorithm>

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

bool affine(const Model &model)
{
    const Index functions = model.n_functions();
    return model.quadratic_terms(0, functions).empty() &&
           std::ranges::all_of(model.roots(0, functions), unrooted);
}

}

bool linear(const Model &model)
{
    return rows_only(model) && affine(model) &&
           std::ranges::all_of(model.variables(0, model.n_variables()), continuous);
}

}
