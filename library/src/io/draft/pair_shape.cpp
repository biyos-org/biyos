#include "io/draft/pair_shape.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "io/draft/draft.hpp"
#include "model/parts/functions/pairs.hpp"
#include "model/utils/checks.hpp"

#include <cmath>
#include <string>

namespace biyos
{

DraftEntry pair_shape(Index function, const QuadraticTerm &term)
{
    const bool diagonal = term.row == term.column;
    const Real value = diagonal ? 2.0 * term.coefficient : term.coefficient;
    if (std::isinf(value))
    {
        const std::string reason = "twice the coefficient of " + pair_name(term) + " overflows";
        throw Error(ErrorKind::Unsupported, item("function", function), reason);
    }
    return DraftEntry{.row = term.column, .column = term.row, .value = value};
}

QuadraticTerm pair_term(const DraftEntry &pair) noexcept
{
    const bool diagonal = pair.row == pair.column;
    return QuadraticTerm{
        .row = pair.column,
        .column = pair.row,
        .coefficient = diagonal ? pair.value / 2.0 : pair.value,
    };
}

}
