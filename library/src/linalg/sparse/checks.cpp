#include "linalg/sparse/checks.hpp"

#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/partner.hpp"

#include <cstddef>
#include <span>
#include <string>

namespace biyos::linalg
{

std::string column_name(Index j)
{
    return "column " + text_of(j);
}

void check_starts(const std::string &object,
                  Index size,
                  std::span<const Offset> starts,
                  std::size_t entries)
{
    if (size < 0)
    {
        refuse(object, "size " + text_of(size) + " is negative");
    }
    if (starts.size() != to_size(size) + 1)
    {
        refuse(object, text_of(starts.size()) + " column starts for size " + text_of(size));
    }
    if (starts.front() != 0)
    {
        refuse(object, "first column start is not zero");
    }
    for (Index j = 0; j < size; ++j)
    {
        if (starts[to_size(j) + 1] < starts[to_size(j)])
        {
            refuse(column_name(j), "ends before it starts");
        }
    }
    if (to_size(starts.back()) != entries)
    {
        refuse(object,
               "column starts end at " + text_of(starts.back()) + " for " + text_of(entries) +
                   " rows");
    }
}

void check_range(Index height, Index j, std::span<const Index> rows)
{
    for (const Index row : rows)
    {
        if (row < 0 || row >= height)
        {
            refuse(column_name(j), "row " + text_of(row) + " out of range");
        }
    }
}

}
