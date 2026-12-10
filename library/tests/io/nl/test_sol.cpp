#include "core/env/status.hpp"
#include "io/nl/sol/codes.hpp"

#include <gtest/gtest.h>

#include <array>

using biyos::TerminationStatus;
using biyos::nl::code_of;

namespace
{

struct Coded
{
    TerminationStatus termination;
    int code;
};

constexpr std::array kCodes{
    Coded{.termination = TerminationStatus::Optimal, .code = 0},
    Coded{.termination = TerminationStatus::LocallySolved, .code = 1},
    Coded{.termination = TerminationStatus::AlmostLocallySolved, .code = 100},
    Coded{.termination = TerminationStatus::Infeasible, .code = 200},
    Coded{.termination = TerminationStatus::LocallyInfeasible, .code = 201},
    Coded{.termination = TerminationStatus::Unbounded, .code = 300},
    Coded{.termination = TerminationStatus::IterationLimit, .code = 400},
    Coded{.termination = TerminationStatus::TimeLimit, .code = 401},
    Coded{.termination = TerminationStatus::CpuTimeLimit, .code = 402},
    Coded{.termination = TerminationStatus::EvaluationLimit, .code = 403},
    Coded{.termination = TerminationStatus::UserStop, .code = 404},
    Coded{.termination = TerminationStatus::SlowProgress, .code = 500},
    Coded{.termination = TerminationStatus::NumericalTrouble, .code = 501},
    Coded{.termination = TerminationStatus::NotSolved, .code = 502},
};

TEST(SolTest, Codes)
{
    for (const Coded &coded : kCodes)
    {
        EXPECT_EQ(code_of(coded.termination), coded.code) << name_of(coded.termination);
    }
}

}
