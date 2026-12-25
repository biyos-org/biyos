#pragma once

#include "core/numbers.hpp"
#include "programs.hpp"

namespace biyos::test
{

struct Best
{
    bool primal = false;
    bool dual = false;
    Real value = 0.0;
};

Best best_of(const Program &program);

}
