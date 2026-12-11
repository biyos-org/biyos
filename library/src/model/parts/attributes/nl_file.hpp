#pragma once

#include "core/numbers.hpp"

#include <optional>
#include <vector>

namespace biyos
{

struct NlFile
{
    std::vector<Index> rows;
    std::vector<Index> columns;
    std::vector<Offset> options;
    std::optional<Real> vbtol;
};

}
