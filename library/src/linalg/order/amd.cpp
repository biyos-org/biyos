#include "linalg/order/amd.hpp"

#include "core/numbers.hpp"
#include "linalg/order/order.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>

namespace biyos::linalg
{

Ordering::Capabilities Amd::capabilities() const noexcept
{
    return {.adjacent = false, .locked = false};
}

void Amd::prepare(Index size, Offset entries)
{
    elimination_.prepare(size, entries);
}

void Amd::fill(const Pattern &graph, const Hints &, std::span<Index> order)
{
    elimination_.run(graph, order);
}

}
