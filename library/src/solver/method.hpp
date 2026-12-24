#pragma once

#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"

namespace biyos::solver
{

struct Method
{
    const Registry &registry;
    const Lookup &lookup;
    Stopping preset;
};

}
