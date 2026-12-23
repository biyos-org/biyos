#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"

namespace biyos::test
{

inline Tolerances default_tolerances()
{
    Env env;
    return Tolerances(Lookup(env.options()));
}

inline Tolerances tolerances_of(Real absolute, Real relative)
{
    Env env;
    Options options(env);
    options.set_double(Option::FeasAbs, absolute);
    options.set_double(Option::FeasRel, relative);
    return Tolerances(Lookup(options));
}

inline Tolerances compare_tolerances(Real absolute, Real relative)
{
    Env env;
    Options options(env);
    options.set_double(Option::CmpAbs, absolute);
    options.set_double(Option::CmpRel, relative);
    return Tolerances(Lookup(options));
}

}
