#include "linalg/sparse/ranges.hpp"

#include "core/numbers.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr Offset kShare = Offset{1} << 18;
constexpr Offset kFill = 24;

Index column_at(std::span<const Offset> starts, std::size_t part, std::size_t parts) noexcept
{
    const Offset target = starts.back() * to_offset(part) / to_offset(parts);
    const auto column = std::ranges::lower_bound(starts, target);
    return to_index(static_cast<std::size_t>(column - starts.begin()));
}

}

Range range_of(std::span<const Offset> starts, std::size_t part, std::size_t parts) noexcept
{
    const Index size = to_index(starts.size() - 1);
    const Index last = part + 1 == parts ? size : column_at(starts, part + 1, parts);
    return {.first = column_at(starts, part, parts), .last = last};
}

std::size_t most_lanes(Index size, Offset entries) noexcept
{
    const Offset least = kShare + kFill * size;
    return to_size((std::max)(entries / least, Offset{1}));
}

}
