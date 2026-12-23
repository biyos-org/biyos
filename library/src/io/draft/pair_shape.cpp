#include "io/draft/pair_shape.hpp"

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "io/draft/draft.hpp"

namespace biyos
{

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
