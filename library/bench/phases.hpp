#pragma once

#include "core/env/env.hpp"
#include "systems.hpp"

#include <ostream>

namespace biyos::bench
{

constexpr int kSolved = 0;
constexpr int kInaccurate = 1;
constexpr int kError = 2;
constexpr int kMismatch = 3;
constexpr int kSingular = 4;

int time_phases(Env &env, const System &system, std::ostream &out);

}
