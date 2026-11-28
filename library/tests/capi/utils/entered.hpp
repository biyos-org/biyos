#pragma once

#include "biyos/biyos.h"
#include "capi/utils/busy.hpp"
#include "capi/utils/entry.hpp"
#include "capi/utils/firewall.hpp"
#include "core/env/env.hpp"

namespace biyos::test
{

template <auto Body, typename... Args> BIYOS_status entered(Env &env, Args... arguments)
{
    const capi::EnvAccess access(env);
    return capi::guard(env.stream(), [&] { capi::admitted<Body>(access, env, arguments...); });
}

}
