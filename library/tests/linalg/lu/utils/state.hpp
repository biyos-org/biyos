#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/lu/update.hpp"
#include "linalg/lu/upper.hpp"

#include <span>

namespace biyos::test
{

bool same(std::span<const Real> a, std::span<const Real> b);
bool same(const linalg::lu::Factors &a, const linalg::lu::Factors &b);
bool same(const linalg::lu::Updates &a, const linalg::lu::Updates &b);
bool linked(const linalg::lu::Upper &upper);

}
