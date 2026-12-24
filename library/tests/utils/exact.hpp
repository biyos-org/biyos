#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::test
{

struct Term
{
    Real left = 0.0;
    Real right = 0.0;
};

int exact_sign(std::span<const Term> sum);

}
