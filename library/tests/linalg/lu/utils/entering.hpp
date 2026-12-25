#pragma once

#include "basis.hpp"
#include "core/numbers.hpp"
#include "linalg/lu/lu.hpp"
#include "linalg/lu/update.hpp"

#include <vector>

namespace biyos::test
{

struct Entering
{
    std::vector<Index> rows;
    std::vector<Real> values;

    linalg::lu::Column column() const { return linalg::lu::Column{.rows = rows, .values = values}; }
};

Entering column_of(const Basis &basis, Index j);
Real pivot_of(linalg::Lu &lu, Index position, const Entering &a);
linalg::lu::Update replace_at(linalg::Lu &lu, Basis &basis, Index position, Index entering);

}
