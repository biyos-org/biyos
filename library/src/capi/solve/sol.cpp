#include "biyos/biyos.h"

#include "capi/solve/result.hpp"
#include "capi/utils/entry.hpp"
#include "core/env/error.hpp"
#include "io/files.hpp"
#include "io/nl/sol/sol.hpp"
#include "model/session/session.hpp"
#include "solver/result.hpp"

#include <string_view>

using biyos::Error;
using biyos::ErrorKind;
using biyos::Session;
using biyos::write_sol;
using biyos::capi::guarded;
using biyos::capi::idle;
using biyos::capi::require;
using biyos::nl::Solution;
using biyos::solver::Result;

namespace
{

void save_sol(const Session &session, const BIYOS_result *res, const char *path)
{
    const BIYOS_result *result = require(res, "res");
    const char *file = require(path, "path");
    if (&result->handle.env() != &session.env())
    {
        throw Error(ErrorKind::InvalidArgument, "result", "belongs to another environment");
    }
    session.check(result->origin);
    idle(session.env(), "environment");
    const Result &core = result->core;
    const Solution solution{.termination = core.termination,
                            .claim = core.claim,
                            .objective = core.objective,
                            .x = core.point.x,
                            .rows = core.point.rows};
    write_sol(session.stream(), session.model(), solution, std::string_view(file));
}

}

BIYOS_status BIYOS_writesol(const BIYOS_result *res, const BIYOS_model *mdl, const char *path)
{
    return guarded<save_sol>(mdl, res, path);
}
