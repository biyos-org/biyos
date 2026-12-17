#pragma once

#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "ipm/newton/constraints.hpp"
#include "ipm/newton/entries.hpp"
#include "linalg/sparse/columns.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm::newton
{

std::optional<Index> threshold_of(const Lookup &lookup);

class Border
{
  public:
    Entries prepare(const linalg::Columns &jacobian, std::optional<Index> threshold);
    void add(std::span<const Offset> slots,
             const Constraints &constraints,
             std::span<const Real> pivots,
             std::span<Real> values) const noexcept;

    Index width() const noexcept;
    std::span<const Index> sparse() const noexcept;

  private:
    std::vector<Index> sparse_;
    std::vector<Index> dense_;
};

}
