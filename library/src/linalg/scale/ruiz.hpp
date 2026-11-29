#pragma once

#include "core/numbers.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Ruiz final : public Scaling
{
  public:
    Ruiz(int sweeps, Real tolerance) noexcept;

    Capabilities capabilities() const noexcept override;
    void prepare(Index size, Offset entries) override;

  private:
    void fill(const Pattern &pattern, std::span<const Real> values, Scale &scale) override;

    void mark(const Pattern &pattern, std::span<const Real> values);
    void measure(const Pattern &pattern, std::span<const Real> values, std::span<const Real> d);
    bool balanced() const noexcept;
    void rescale(std::span<Real> d) const noexcept;

    int sweeps_;
    Real tolerance_;
    std::vector<Real> norms_;
    std::vector<bool> zero_rows_;
};

}
