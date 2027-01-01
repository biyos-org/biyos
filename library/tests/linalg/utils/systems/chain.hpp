#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/matrix.hpp"

namespace biyos::test
{

struct Chain
{
    Index stages;
    Index width;
    Real pivot;
};

linalg::Matrix chained(const Chain &chain);

}
