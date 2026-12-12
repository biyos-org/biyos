#include "linalg/order/natural.hpp"

#include "core/numbers.hpp"
#include "linalg/order/order.hpp"
#include "linalg/sparse/pattern.hpp"

#include <numeric>
#include <span>

namespace biyos::linalg
{

Ordering::Capabilities Natural::capabilities() const noexcept
{
    return {.adjacent = false, .locked = false};
}

void Natural::prepare(Index, Offset) {}

void Natural::fill(const Pattern &, const Hints &, std::span<Index> order)
{
    std::iota(order.begin(), order.end(), Index{0});
}

}
