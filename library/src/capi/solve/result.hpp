#pragma once

#include "biyos/biyos.h"
#include "capi/utils/busy.hpp"
#include "capi/utils/entry.hpp"
#include "capi/utils/firewall.hpp"
#include "core/env/env.hpp"
#include "model/session/session.hpp"
#include "solver/result.hpp"

#include <utility>

struct BIYOS_result final
{
    BIYOS_result(biyos::Env &env, biyos::Revision revision, biyos::solver::Result result)
        : handle(env), origin(revision), core(std::move(result))
    {
    }

    biyos::Env::Handle handle;
    biyos::Revision origin;
    biyos::solver::Result core;
};

namespace biyos::capi
{

template <auto Body, typename... Args>
BIYOS_status guarded(const BIYOS_result *res, Args... arguments) noexcept
{
    if (res == nullptr)
    {
        return BIYOS_ERR_BADARG;
    }
    Env &env = res->handle.env();
    const EnvAccess access(env);
    return guard(env.stream(), [&] { admitted<Body>(access, res->core, arguments...); });
}

}
