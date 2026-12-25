#pragma once

#include "basis.hpp"
#include "core/numbers.hpp"
#include "linalg/lu/lu.hpp"

namespace biyos::test
{

struct Accuracy
{
    Real solved = 0.0;
    Real refined = 0.0;
};

Accuracy accuracy_of(linalg::Lu &lu, const Basis &basis);

}
