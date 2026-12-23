#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/columns.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

enum class Logical
{
    Unit,
    Negated,
};

struct Source
{
    const Columns &columns;
    std::span<const Real> values;
    Logical logical;
};

Real value_of(Logical logical) noexcept;
std::span<const Real> column_values(const Source &source, Index j) noexcept;
void check_source(const Source &source,
                  std::span<const Index> chosen,
                  Real u,
                  std::vector<Index> &marks);

}
