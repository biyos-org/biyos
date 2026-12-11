#pragma once

#include "core/env/env.hpp"
#include "systems.hpp"
#include "utils/record.hpp"

namespace biyos::bench
{

Record time_phases(Env &env, const System &system);

}
