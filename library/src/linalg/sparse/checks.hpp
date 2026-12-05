#pragma once

#include "core/numbers.hpp"

#include <cstddef>
#include <span>
#include <string>

namespace biyos::linalg
{

std::string column_name(Index j);
void check_starts(const std::string &object,
                  Index size,
                  std::span<const Offset> starts,
                  std::size_t entries);
void check_range(Index height, Index j, std::span<const Index> rows);

}
