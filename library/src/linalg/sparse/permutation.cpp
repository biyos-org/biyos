#include "linalg/sparse/permutation.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"

#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr Index kUnset = -1;

[[noreturn]] void refuse(Index k, const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, "position " + text_of(k), reason);
}

std::vector<Index> inverse_of(std::span<const Index> order)
{
    const Index n = to_index(order.size());
    std::vector<Index> inverse(order.size(), kUnset);
    for (Index k = 0; k < n; ++k)
    {
        const Index i = order[to_size(k)];
        if (i < 0 || i >= n)
        {
            refuse(k, "index " + text_of(i) + " out of range");
        }
        if (inverse[to_size(i)] != kUnset)
        {
            refuse(k, "repeated index " + text_of(i));
        }
        inverse[to_size(i)] = k;
    }
    return inverse;
}

}

Permutation::Permutation(std::vector<Index> order)
    : order_(std::move(order)), inverse_(inverse_of(order_))
{
}

Index Permutation::size() const noexcept
{
    return to_index(order_.size());
}

std::span<const Index> Permutation::order() const noexcept
{
    return order_;
}

std::span<const Index> Permutation::inverse() const noexcept
{
    return inverse_;
}

}
