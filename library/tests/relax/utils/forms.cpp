#include "forms.hpp"

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "relax/extended/columns.hpp"

#include <span>
#include <variant>
#include <vector>

namespace biyos::test
{

using relax::Columns;
using relax::Form;

Terms terms_of(std::span<const LinearTerm> terms)
{
    Terms held;
    for (const LinearTerm &term : terms)
    {
        held.emplace_back(term.variable, term.coefficient);
    }
    return held;
}

Terms terms_of(const Form &form)
{
    return terms_of(std::span(form.terms));
}

const Form &form_of(const Columns &columns, Index column)
{
    return std::get<Form>(columns.definition(column));
}

}
