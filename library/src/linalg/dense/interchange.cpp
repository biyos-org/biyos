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

[[noreturn]] void refuse(Index index, Index columns)
{
    throw Error(ErrorKind::InvalidArgument,
                "interchange",
                "index " + text_of(index) + " is outside " + text_of(columns) + " columns");
}

void check_index(Index index, Index columns)
{
    if (index < 0 || index >= columns)
    {
        refuse(index, columns);
    }
}

}

void interchange(Tile<Real> lower, Index i, Index j)
{
    const Index rows = lower.rows();
    const Index columns = lower.columns();
    if (columns > rows)
    {
        throw Error(ErrorKind::InvalidArgument,
                    "interchange",
                    "columns are " + text_of(columns) + ", above " + text_of(rows) + " rows");
    }
    check_index(i, columns);
    check_index(j, columns);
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
    for (Index m = j + 1; m < rows; ++m)
    {
        std::swap(lower.at(m, i), lower.at(m, j));
    }
    std::swap(lower.at(i, i), lower.at(j, j));
}

}
