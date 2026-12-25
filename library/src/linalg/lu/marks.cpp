#include "linalg/lu/marks.hpp"

#include "core/text/text.hpp"

namespace biyos::linalg::lu
{

void reset(Marks &marks, Index size)
{
    marks.stamps.assign(to_size(size), 0);
    marks.stamp = 0;
}

void next(Marks &marks) noexcept
{
    ++marks.stamp;
}

bool repeated(Marks &marks, Index row) noexcept
{
    Offset &stamp = marks.stamps[to_size(row)];
    const bool result = stamp == marks.stamp;
    stamp = marks.stamp;
    return result;
}

std::string repeat_text(Index row)
{
    return "row " + text_of(row) + " appears twice";
}

}
