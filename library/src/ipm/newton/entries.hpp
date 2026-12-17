#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <functional>
#include <initializer_list>
#include <span>
#include <vector>

namespace biyos::ipm::newton
{

struct Entry
{
    Index row;
    Index column;
};

using Entries = std::vector<Entry>;

Entry lower(Index i, Index j) noexcept;
Entries hessian_entries(const linalg::Pattern &hessian);
Entries jacobian_entries(const linalg::Columns &jacobian, Index shift);
Entries member_entries(std::span<const Index> members, Index columns, Index shift);
Entries diagonal_entries(Index size);
bool all_diagonal(const Entries &entries) noexcept;
linalg::Pattern pattern_of(Index size,
                           std::initializer_list<std::reference_wrapper<const Entries>> groups);
std::vector<Offset> slots_of(const linalg::Pattern &pattern, const Entries &entries);

}
