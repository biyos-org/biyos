#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/matrix.hpp"

#include <span>

namespace biyos::test
{

struct Star
{
    Index leaves;
    Index border;
    Real pivot;
    Real corner;
};

linalg::Matrix stars(std::span<const Star> shapes);

}
