#pragma once

#include "core/numbers.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>

namespace biyos::linalg
{

class Unscaled final : public Scaling
{
  public:
    Capabilities capabilities() const noexcept override;
    void prepare(Index size, Offset entries) override;

  private:
    void fill(const Pattern &pattern, std::span<const Real> values, Scale &scale) override;
};

}
