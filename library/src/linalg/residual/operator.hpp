#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/image.hpp"

#include <span>

namespace biyos::linalg
{

template <typename A>
concept linear_operator =
    requires(const A &a, std::span<const Real> x, const Image &y) { a.apply(x, y); };

class Operator
{
  public:
    template <linear_operator A>
    explicit Operator(const A &a) noexcept : target_(&a), apply_(&apply_of<A>)
    {
    }

    void apply(std::span<const Real> x, const Image &y) const { apply_(target_, x, y); }

  private:
    using Apply = void (*)(const void *, std::span<const Real>, const Image &);

    template <linear_operator A>
    static void apply_of(const void *a, std::span<const Real> x, const Image &y)
    {
        static_cast<const A *>(a)->apply(x, y);
    }

    const void *target_;
    Apply apply_;
};

}
