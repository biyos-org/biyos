#pragma once

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "simplex/basis/basis.hpp"

#include <vector>

namespace biyos::test
{

std::vector<Index> held(const simplex::Basis &basis);
std::vector<basis::Status> statuses_of(const simplex::Basis &basis);

}
