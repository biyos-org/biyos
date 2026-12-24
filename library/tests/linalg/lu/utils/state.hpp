#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/factors.hpp"

#include <span>

namespace biyos::test
{

bool same(std::span<const Real> a, std::span<const Real> b);
bool same(const linalg::lu::Factors &a, const linalg::lu::Factors &b);

}
