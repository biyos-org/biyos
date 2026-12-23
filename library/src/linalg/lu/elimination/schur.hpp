#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/elimination/elimination.hpp"

namespace biyos::linalg::lu
{

Room update(Elimination &elimination, Index step) noexcept;

}
