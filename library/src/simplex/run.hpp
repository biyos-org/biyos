#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/form/form.hpp"
#include "simplex/outcome.hpp"

namespace biyos::simplex
{

struct Run
{
    const Form &form;
    const Tolerances &tolerances;
    const Deadline &deadline;
    Timing timing;
    Index limit;
    Basis basis;
    Factor factor;
    Record record;
};

}
