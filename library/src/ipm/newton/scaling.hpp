#pragma once

#include "core/numbers.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/newton/entries.hpp"

#include <span>
#include <vector>

namespace biyos::ipm::newton
{

class Scaling
{
  public:
    Entries prepare(const Blocks &blocks);
    void scale(const Iterate &iterate);
    void add(std::span<const Offset> slots, std::span<Real> values) const noexcept;
    void subtract(Real mu, std::span<Real> bx, std::span<Real> bs);
    void recover(Iterate &direction);

  private:
    std::span<Real> sigma(Index block) noexcept;
    std::span<Real> part(std::vector<Real> &all, Index block) const noexcept;

    const Blocks *blocks_ = nullptr;
    std::vector<Real> weights_;
    std::vector<Index> starts_;
    std::vector<Real> sigma_;
    std::vector<Real> u_;
    std::vector<Real> w_;
    std::vector<Real> right_;
    std::vector<Real> du_;
};

}
