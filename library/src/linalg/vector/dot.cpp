#include "linalg/vector/dot.hpp"

#include "core/numbers.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr std::size_t kSums = 4;

template <typename Term> Real summed(std::size_t size, Term term) noexcept
{
    std::array<Real, kSums> sums{};
    std::size_t i = 0;
    for (; i + kSums <= size; i += kSums)
    {
        for (std::size_t k = 0; k < kSums; ++k)
        {
            sums[k] += term(i + k);
        }
    }
    Real sum = (sums[0] + sums[1]) + (sums[2] + sums[3]);
    for (; i < size; ++i)
    {
        sum += term(i);
    }
    return sum;
}

}

Real dot(std::span<const Real> x, std::span<const Real> y) noexcept
{
    return summed(x.size(), [&](std::size_t i) { return x[i] * y[i]; });
}

Real dot(std::span<const Real> x, std::span<const Real> y, std::span<const Index> rows) noexcept
{
    return summed(x.size(), [&](std::size_t i) { return x[i] * y[to_size(rows[i])]; });
}

}
