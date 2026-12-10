#pragma once

#include <biyos/biyos.h>

#include <memory>

namespace biyos::cli
{

struct EnvFree
{
    void operator()(BIYOS_env *env) const { BIYOS_freeenv(env); }
};

using Env = std::unique_ptr<BIYOS_env, EnvFree>;

}
