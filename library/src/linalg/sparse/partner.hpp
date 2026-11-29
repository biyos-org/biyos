#pragma once

#include "core/numbers.hpp"

#include <span>
#include <string>

namespace biyos::linalg
{

constexpr Index kAlone = -1;

[[noreturn]] void refuse(const std::string &object, const std::string &reason);
void check_pairs(Index size, std::span<const Index> pairs);

}
