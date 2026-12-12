#include "linalg/sparse/partner.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace biyos::linalg
{

namespace
{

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

}

void refuse(const std::string &object, const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, object, reason);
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

void check_signs(Index n, std::span<const std::int8_t> signs)
{
    check_length("signs", signs, n);
    for (std::size_t i = 0; i < signs.size(); ++i)
    {
        if (signs[i] != 1 && signs[i] != -1)
        {
            refuse("sign of " + text_of(i), "is " + text_of(signs[i]) + ", not 1 or -1");
        }
    }
}

}
