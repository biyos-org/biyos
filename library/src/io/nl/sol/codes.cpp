#include "io/nl/sol/codes.hpp"

#include "core/env/status.hpp"

namespace biyos::nl
{

int code_of(TerminationStatus termination) noexcept
{
    switch (termination)
    {
    case TerminationStatus::Optimal:
        return 0;
    case TerminationStatus::LocallySolved:
        return 1;
    case TerminationStatus::AlmostLocallySolved:
        return 100;
    case TerminationStatus::Infeasible:
        return 200;
    case TerminationStatus::LocallyInfeasible:
        return 201;
    case TerminationStatus::Unbounded:
        return 300;
    case TerminationStatus::IterationLimit:
        return 400;
    case TerminationStatus::TimeLimit:
        return 401;
    case TerminationStatus::CpuTimeLimit:
        return 402;
    case TerminationStatus::EvaluationLimit:
        return 403;
    case TerminationStatus::UserStop:
        return 404;
    case TerminationStatus::NodeLimit:
        return 405;
    case TerminationStatus::SlowProgress:
        return 500;
    case TerminationStatus::NumericalTrouble:
        return 501;
    case TerminationStatus::NotSolved:
        break;
    }
    return 502;
}

}
