#pragma once

#include <biyos/biyos.h>

#include <memory>

namespace biyos::cli
{

struct EnvFree
{
    void operator()(BIYOS_env *env) const { BIYOS_freeenv(env); }
};

struct ModelFree
{
    void operator()(BIYOS_model *mdl) const { BIYOS_freemdl(mdl); }
};

using Env = std::unique_ptr<BIYOS_env, EnvFree>;
using Model = std::unique_ptr<BIYOS_model, ModelFree>;

}
