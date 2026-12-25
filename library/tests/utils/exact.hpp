#pragma once

#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

struct Term
{
    Real left = 0.0;
    Real right = 0.0;
};

class Exact
{
  public:
    Exact() = default;
    explicit Exact(Real value);

    Exact &operator+=(const Exact &other);
    friend Exact operator*(const Exact &left, const Exact &right);

    int sign() const noexcept;
    Real value() const noexcept;

  private:
    std::vector<Real> parts_;
};

Exact exact_sum(std::span<const Term> sum);
int exact_sign(std::span<const Term> sum);

}
