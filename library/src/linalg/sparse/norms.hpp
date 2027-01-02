#pragma once

#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg
{

enum class Pairing
{
    Chained,
    Paired,
};

void column_largest(const Pattern &pattern,
                    std::span<const Real> values,
                    std::span<const Real> scale,
                    Pairing pairing,
                    std::span<Real> largest) noexcept;

class Norms
{
  public:
    Norms(Pool &pool, std::size_t threads) noexcept;

    void prepare(Index size, Offset entries);
    void measure(const Pattern &pattern,
                 std::span<const Real> values,
                 std::span<const Real> scale,
                 Pairing pairing,
                 std::span<Real> largest) noexcept;

  private:
    Pool &pool_;
    std::size_t threads_;
    std::vector<std::vector<Real>> lanes_;
};

}
