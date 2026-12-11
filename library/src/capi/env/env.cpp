#include "biyos/biyos.h"

#include "capi/bricks/builtin.hpp"
#include "capi/utils/codes.hpp"
#include "capi/utils/entry.hpp"
#include "capi/utils/firewall.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "solver/bricks.hpp"

#include <cstddef>
#include <memory>
#include <string>

using biyos::Env;
using biyos::Error;
using biyos::ErrorKind;
using biyos::RecordView;
using biyos::capi::builtins_of;
using biyos::capi::guard;
using biyos::capi::guarded;
using biyos::capi::handle_of;
using biyos::capi::status_of;
using biyos::capi::writable;
using biyos::solver::add_bricks;

namespace
{

constexpr std::size_t kErrorSize = offsetof(BIYOS_error, msg) + sizeof(BIYOS_error::msg);

BIYOS_env *created()
{
    auto env = std::make_unique<BIYOS_env>();
    add_bricks(env->core.registry(), env->core.pool());
    env->builtins = builtins_of(env.get());
    return env.release();
}

void freeable(Env &env)
{
    if (writable(env).handles() > 0)
    {
        const std::string reason =
            "has a model, a result or a linear solver instance that is not freed";
        throw Error(ErrorKind::InvalidArgument, "environment", reason);
    }
}

}

BIYOS_status BIYOS_newenv(BIYOS_env **env)
{
    if (env == nullptr)
    {
        return BIYOS_ERR_BADARG;
    }
    *env = nullptr;
    return guard([&] { *env = created(); });
}

BIYOS_status BIYOS_freeenv(BIYOS_env *env)
{
    if (env == nullptr)
    {
        return BIYOS_OK;
    }
    const BIYOS_status status = guarded<freeable>(env);
    if (status == BIYOS_OK)
    {
        delete env;
    }
    return status;
}

BIYOS_status BIYOS_lasterror(const BIYOS_env *env, BIYOS_error *err)
{
    if (env == nullptr || err == nullptr || err->size < kErrorSize)
    {
        return BIYOS_ERR_BADARG;
    }
    const RecordView record = env->core.last_error();
    err->status = record.kind ? status_of(*record.kind) : BIYOS_OK;
    err->mdl = handle_of(record.model);
    err->msg = record.text;
    return BIYOS_OK;
}

BIYOS_status BIYOS_interrupt(BIYOS_env *env)
{
    if (env == nullptr)
    {
        return BIYOS_ERR_BADARG;
    }
    env->core.interrupt().request();
    return BIYOS_OK;
}
