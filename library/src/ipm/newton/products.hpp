#pragma once

#include "core/numbers.hpp"
#include "ipm/newton/constraints.hpp"
#include "ipm/newton/entries.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::ipm::newton
{

Real products_of(const linalg::Columns &jacobian, std::span<const Index> columns) noexcept;

class Products
{
  public:
    void prepare(const linalg::Columns &jacobian, std::span<const Index> columns);
    Offset entries() const noexcept;
    linalg::Pattern pattern(const linalg::Columns &jacobian, const Entries &border, Index width);
    void add(const linalg::Pattern &pattern,
             const Constraints &constraints,
             std::span<const Real> pivots,
             std::span<Real> values) noexcept;

  private:
    struct Range
    {
        std::size_t first;
        std::size_t last;
    };

    void rewind(const linalg::Columns &jacobian);
    std::span<Index> reach(const linalg::Columns &jacobian, Index column);
    Range advance(const linalg::Columns &jacobian, Index j) noexcept;
    void collect(const linalg::Pattern &pattern, Index column, std::span<Real> values) noexcept;

    linalg::Columns members_{0, {0}, {}};
    std::vector<Offset> next_;
    std::vector<Index> seen_;
    std::vector<Index> reached_;
    std::vector<Real> sums_;
    Offset entries_ = 0;
};

}
