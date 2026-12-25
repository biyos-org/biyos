#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"

namespace biyos::test
{

inline constexpr Real kThreshold = 0.1;

struct Setting
{
    Env env;
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Tolerances tolerances{Lookup(env.options())};
};

}
