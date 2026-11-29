#pragma once

#include "core/numbers.hpp"

#include <random>
#include <vector>

namespace biyos::test
{

using Engine = std::mt19937_64;

Index below(Engine &engine, Index n);
Real signed_draw(Engine &engine, Real magnitude);
Real dyadic(Engine &engine);
Real pivot(Engine &engine);
std::vector<Index> shuffled(Engine &engine, Index n);

}
