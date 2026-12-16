#include "biyos/biyos.h"

#include "capi/evaluation/cache.hpp"
#include "capi/solve/result.hpp"
#include "capi/utils/entry.hpp"
#include "model/session/session.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

using biyos::Revision;
using biyos::Session;
using biyos::capi::claim;
using biyos::capi::guarded;
using biyos::capi::require;
using biyos::capi::Running;
using biyos::solver::Result;

namespace
{

void solve_model(Session &session, BIYOS_result **res)
{
    BIYOS_result **made = require(res, "res");
    claim(session);
    const Running running(session);
    const Revision origin = session.revision();
    *made = new BIYOS_result(session.env(), origin, biyos::solver::solve(session));
}

void freeable(const Result &) {}

}

BIYOS_status BIYOS_solve(BIYOS_model *mdl, BIYOS_result **res)
{
    if (res != nullptr)
    {
        *res = nullptr;
    }
    return guarded<solve_model>(mdl, res);
}

BIYOS_status BIYOS_freeres(BIYOS_result *res)
{
    if (res == nullptr)
    {
        return BIYOS_OK;
    }
    const BIYOS_status status = guarded<freeable>(res);
    if (status == BIYOS_OK)
    {
        delete res;
    }
    return status;
}
