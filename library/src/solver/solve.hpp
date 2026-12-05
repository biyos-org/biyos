#pragma once

#include "core/numbers.hpp"
#include "model/session/session.hpp"
#include "solver/result.hpp"

#include <span>

namespace biyos::solver
{

Result solve(Session &session);
Result solve(Session &session, std::span<const Real> start);

}
