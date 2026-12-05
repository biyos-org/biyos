#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/sparse/matrix.hpp"

#include <optional>

namespace biyos::bench
{

struct System
{
    linalg::Matrix matrix;
    std::optional<linalg::Inertia> inertia;
};

System kkt(Index dimensions, Index side, Index rows);

}
