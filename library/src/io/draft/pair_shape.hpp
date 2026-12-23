#pragma once

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "io/draft/draft.hpp"

namespace biyos
{

DraftEntry pair_shape(Index function, const QuadraticTerm &term);
QuadraticTerm pair_term(const DraftEntry &pair) noexcept;

}
