#pragma once

#include "core/numbers.hpp"
#include "exact.hpp"
#include "model/model.hpp"
#include "relax/extended/columns.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

using Point = std::vector<Exact>;

Exact value_of(const Model &model, Index function, const Point &x);
Point lifted(const relax::Columns &columns, std::span<const Real> users);

}
