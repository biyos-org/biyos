#pragma once

#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "solver/method.hpp"
#include "solver/result.hpp"
#include "solver/root.hpp"

namespace biyos::solver::search
{

Result solve(const Root &root, const Method &method, const Deadline &deadline, Timing timing);

}
