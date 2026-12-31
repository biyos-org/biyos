#include "linalg/dense/interchange.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/tile.hpp"

#include <utility>

namespace biyos::linalg
{

namespace
{

[[noreturn]] void refuse(Index index, Index n)
{
    throw Error(ErrorKind::InvalidArgument,
                "interchange",
                "index " + text_of(index) + " is outside " + text_of(n) + " rows");
}

void check_index(Index index, Index n)
{
    if (index < 0 || index >= n)
    {
        refuse(index, n);
    }
}

}

void interchange(Tile<Real> lower, Index i, Index j)
{
    const Index n = lower.rows();
    if (lower.columns() != n)
    {
        throw Error(ErrorKind::InvalidArgument,
                    "interchange",
                    "columns are " + text_of(lower.columns()) + ", not " + text_of(n));
    }
    check_index(i, n);
    check_index(j, n);
    if (i > j)
    {
        std::swap(i, j);
    }
    for (Index m = 0; m < i; ++m)
    {
        std::swap(lower.at(i, m), lower.at(j, m));
    }
    for (Index m = i + 1; m < j; ++m)
    {
        std::swap(lower.at(m, i), lower.at(j, m));
    }
    for (Index m = j + 1; m < n; ++m)
    {
        std::swap(lower.at(m, i), lower.at(m, j));
    }
    std::swap(lower.at(i, i), lower.at(j, j));
}

}
