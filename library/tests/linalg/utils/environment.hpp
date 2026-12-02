#pragma once

#include "core/env/env.hpp"
#include "linalg/bricks.hpp"

#include <memory>

namespace biyos::test
{

inline std::unique_ptr<Env> linalg_env()
{
    auto env = std::make_unique<Env>();
    linalg::add_bricks(env->registry(), env->pool());
    return env;
}

}
