#pragma once

#include "core/numbers.hpp"

#include <string>
#include <vector>

namespace biyos::linalg::lu
{

struct Marks
{
    std::vector<Offset> stamps;
    Offset stamp = 0;
};

void reset(Marks &marks, Index size);
void next(Marks &marks) noexcept;
bool repeated(Marks &marks, Index row) noexcept;
std::string repeat_text(Index row);

}
