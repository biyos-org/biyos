#pragma once

#include "core/numbers.hpp"
#include "simplex/form/form.hpp"

#include <vector>

namespace biyos::simplex
{

std::vector<Real> balance(const Form &form);

}
