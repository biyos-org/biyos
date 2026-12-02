#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

template <typename A>
concept linear_operator = requires(const A &a, std::span<const Real> x, std::span<Real> y) {
    a.apply(x, y);
    a.apply_abs(x, y);
};

class Operator
{
  public:
    template <linear_operator A>
    explicit Operator(const A &a) noexcept
        : target_(&a), apply_(&apply_of<A>), apply_abs_(&apply_abs_of<A>)
    {
    }

    void apply(std::span<const Real> x, std::span<Real> y) const { apply_(target_, x, y); }
    void apply_abs(std::span<const Real> x, std::span<Real> y) const { apply_abs_(target_, x, y); }

  private:
    using Product = void (*)(const void *, std::span<const Real>, std::span<Real>);

    template <linear_operator A>
    static void apply_of(const void *a, std::span<const Real> x, std::span<Real> y)
    {
        static_cast<const A *>(a)->apply(x, y);
    }

    template <linear_operator A>
    static void apply_abs_of(const void *a, std::span<const Real> x, std::span<Real> y)
    {
        static_cast<const A *>(a)->apply_abs(x, y);
    }

    const void *target_;
    Product apply_;
    Product apply_abs_;
};

}
