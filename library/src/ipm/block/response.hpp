#pragma once

#include "core/numbers.hpp"
#include "ipm/block/blocks.hpp"

#include <span>
#include <vector>

namespace biyos::ipm
{

class Response
{
  public:
    explicit Response(const Blocks &blocks);

    void dual(std::span<const Real> u,
              std::span<const Real> w,
              std::span<const Real> du,
              Real mu,
              std::span<Real> dw);
    Real bend(std::span<const Real> u, std::span<const Real> w, std::span<const Real> du);

  private:
    const Blocks &blocks_;
    std::vector<Index> starts_;
    std::vector<Real> sigma_;
    std::vector<Real> right_;
    std::vector<Real> force_;
};

}
