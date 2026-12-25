#pragma once

#include "core/numbers.hpp"
#include "simplex/pricing/pricing.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::simplex
{

class Dse final : public Pricing
{
  public:
    bool needs_tau() const noexcept override;
    void reset(Index rows) override;
    void restart(Index position) override;
    std::optional<Index> select(std::span<const Real> infeasibilities) const override;
    void update(const Pivot &pivot) override;
    std::span<const Real> weights() const noexcept override;

  private:
    std::vector<Real> weights_;
};

}
