#include "linalg/order/order.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/partner.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos::linalg
{

namespace
{

[[noreturn]] void refuse(const std::string &object, const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, object, reason);
}

[[noreturn]] void refuse_pair(Index i, const std::string &reason)
{
    refuse("pair of " + text_of(i), reason);
}

void check_partner(std::span<const Index> pairs, Index i)
{
    const Index partner = pairs[to_size(i)];
    const Index n = to_index(pairs.size());
    if (partner == kAlone)
    {
        return;
    }
    if (partner < 0 || partner >= n)
    {
        refuse_pair(i, "partner " + text_of(partner) + " out of range");
    }
    if (partner == i)
    {
        refuse_pair(i, "is itself");
    }
    if (pairs[to_size(partner)] != i)
    {
        refuse_pair(i, "partner " + text_of(partner) + " is paired elsewhere");
    }
}

void check_pairs(Index size, std::span<const Index> pairs)
{
    if (pairs.empty())
    {
        return;
    }
    if (pairs.size() != to_size(size))
    {
        refuse("pairs", text_of(pairs.size()) + " partners for size " + text_of(size));
    }
    for (Index i = 0; i < size; ++i)
    {
        check_partner(pairs, i);
    }
}

}

Permutation Ordering::order(const Pattern &graph, std::span<const Index> pairs, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "order");
    check_pairs(graph.size(), pairs);
    std::vector<Index> order(to_size(graph.size()));
    fill(graph, order);
    return Permutation(std::move(order));
}

}
