#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/image.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Columns
{
  public:
    Columns(Index height, std::vector<Offset> starts, std::vector<Index> rows);

    Index height() const noexcept;
    Index width() const noexcept;
    Offset entries() const noexcept;
    std::span<const Offset> starts() const noexcept;
    std::span<const Index> rows() const noexcept;
    std::span<const Index> column(Index j) const noexcept;

  private:
    Index height_;
    std::vector<Offset> starts_;
    std::vector<Index> rows_;
};

void multiply(const Columns &columns,
              std::span<const Real> values,
              std::span<const Real> x,
              std::span<Real> y) noexcept;
void multiply_transposed(const Columns &columns,
                         std::span<const Real> values,
                         std::span<const Real> x,
                         std::span<Real> y) noexcept;
void multiply_both(const Columns &columns,
                   std::span<const Real> values,
                   std::span<const Real> x,
                   std::span<const Real> z,
                   const Image &product,
                   const Image &transposed) noexcept;

}
