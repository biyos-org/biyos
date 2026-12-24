#pragma once

#include "bounds.hpp"
#include "core/numbers.hpp"
#include "linalg/lu/lu.hpp"

#include <span>

namespace biyos::test
{

Growth growth_of(const linalg::Lu &lu, std::span<const Real> x);
Growth transposed_growth_of(const linalg::Lu &lu, std::span<const Real> y);

}
