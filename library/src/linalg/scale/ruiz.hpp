#pragma once

#include "core/numbers.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/norms.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Ruiz final : public Scaling
{
  public:
    Ruiz(int sweeps, Real tolerance, Norms norms) noexcept;

    Capabilities capabilities() const noexcept override;
    void prepare(Index size, Offset entries) override;

  private:
    void fill(const Pattern &pattern, std::span<const Real> values, Scale &scale) override;

    void mark();
    bool balanced() const noexcept;
    void rescale(std::span<Real> d) const noexcept;

    int sweeps_;
    Real tolerance_;
    Norms norms_;
    std::vector<Real> largest_;
    std::vector<bool> zero_rows_;
};

}
