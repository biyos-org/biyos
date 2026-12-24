#pragma once

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "relax/extended/columns.hpp"

#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

using Terms = std::vector<std::pair<Index, Real>>;

Terms terms_of(std::span<const LinearTerm> terms);
Terms terms_of(const relax::Form &form);
const relax::Form &form_of(const relax::Columns &columns, Index column);

}
