#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"

#include <ostream>

namespace biyos::bench
{

void time_front(Env &env, Index size, Index summed, std::ostream &out);

}
