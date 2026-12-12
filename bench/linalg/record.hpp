#pragma once

#include "linalg/factor.hpp"
#include "linalg/systems.hpp"

namespace bench
{

int report(const System &system, const Factored &factored);

}
