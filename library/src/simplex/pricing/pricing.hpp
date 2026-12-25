#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"

#include <optional>
#include <span>
#include <string_view>

namespace biyos::simplex
{

struct Pivot
{
    Index position;
    std::span<const Real> column;
    std::span<const Real> row;
    std::span<const Real> rho;
    std::span<const Real> tau;
    Real leaving;
};

class Pricing : public Brick
{
  public:
    static constexpr std::string_view kRole = "pricing";

    virtual bool needs_tau() const noexcept = 0;
    virtual void reset(Index rows) = 0;
    virtual void restart(Index position) = 0;
    virtual std::optional<Index> select(std::span<const Real> infeasibilities) const = 0;
    virtual void update(const Pivot &pivot) = 0;
    virtual std::span<const Real> weights() const noexcept = 0;
};

}
