#pragma once

#include "core/env/env.hpp"
#include "simplex/bricks.hpp"

#include <memory>

namespace biyos::test
{

inline std::unique_ptr<Env> simplex_env()
{
    auto env = std::make_unique<Env>();
    simplex::add_bricks(env->registry());
    return env;
}

}
