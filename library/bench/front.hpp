#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "utils/record.hpp"

namespace biyos::bench
{

Record time_front(Env &env, Index size, Index summed);

}
