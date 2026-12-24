#include "tool.hpp"

#include <biyos/biyos.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>

namespace
{

using bench::check;
using bench::EnvPtr;
using bench::Figures;
using bench::finish;
using bench::ModelPtr;
using bench::Outcome;

constexpr int kConverged = 0;
constexpr int kStopped = 3;
constexpr Outcome kMismatch{.name = "mismatch", .code = 1};
constexpr Outcome kUnknown{.name = "unknown", .code = kStopped};
constexpr std::size_t kName = 32;

struct Termination
{
    BIYOS_int code;
    Outcome outcome;
};

constexpr std::array kTerminations{
    Termination{.code = BIYOS_TRM_NONE, .outcome = {.name = "none", .code = kStopped}},
    Termination{.code = BIYOS_TRM_OPTIMAL, .outcome = {.name = "optimal", .code = kConverged}},
    Termination{.code = BIYOS_TRM_LOCAL, .outcome = {.name = "local", .code = kConverged}},
    Termination{.code = BIYOS_TRM_NEARLOCAL, .outcome = {.name = "nearlocal", .code = kConverged}},
    Termination{.code = BIYOS_TRM_ITERLIM, .outcome = {.name = "iterlim", .code = kStopped}},
    Termination{.code = BIYOS_TRM_TIMELIM, .outcome = {.name = "timelim", .code = kStopped}},
    Termination{.code = BIYOS_TRM_CPULIM, .outcome = {.name = "cpulim", .code = kStopped}},
    Termination{.code = BIYOS_TRM_EVALLIM, .outcome = {.name = "evallim", .code = kStopped}},
    Termination{.code = BIYOS_TRM_STOP, .outcome = {.name = "stop", .code = kStopped}},
    Termination{.code = BIYOS_TRM_NODELIM, .outcome = {.name = "nodelim", .code = kStopped}},
    Termination{.code = BIYOS_TRM_INFEAS, .outcome = {.name = "infeas", .code = kStopped}},
    Termination{.code = BIYOS_TRM_LOCINFEAS, .outcome = {.name = "locinfeas", .code = kStopped}},
    Termination{.code = BIYOS_TRM_UNBND, .outcome = {.name = "unbnd", .code = kStopped}},
    Termination{.code = BIYOS_TRM_SLOW, .outcome = {.name = "slow", .code = kStopped}},
    Termination{.code = BIYOS_TRM_NUMERIC, .outcome = {.name = "numeric", .code = kStopped}},
};

struct Claim
{
    BIYOS_int code;
    std::string_view name;
};

constexpr std::array kClaims{
    Claim{.code = BIYOS_CLM_NONE, .name = "none"},
    Claim{.code = BIYOS_CLM_LOCAL, .name = "local"},
    Claim{.code = BIYOS_CLM_GLOBAL, .name = "global"},
};

struct ResultFree
{
    void operator()(BIYOS_result *result) const { BIYOS_freeres(result); }
};

using ResultPtr = std::unique_ptr<BIYOS_result, ResultFree>;

Outcome outcome_of(BIYOS_int termination)
{
    const auto found = std::ranges::find(kTerminations, termination, &Termination::code);
    return found == kTerminations.end() ? kUnknown : found->outcome;
}

std::string claim_of(BIYOS_int claim)
{
    const auto found = std::ranges::find(kClaims, claim, &Claim::code);
    return found == kClaims.end() ? std::to_string(claim) : std::string(found->name);
}

std::string test_name(BIYOS_env *env, const BIYOS_result *result, BIYOS_index idx)
{
    std::string name(kName, '\0');
    std::size_t length = 0;
    check(env, BIYOS_getrestestname(result, idx, name.size(), name.data(), &length));
    if (length >= name.size())
    {
        name.resize(length + 1);
        check(env, BIYOS_getrestestname(result, idx, name.size(), name.data(), &length));
    }
    name.resize(length);
    return name;
}

void add_tests(BIYOS_env *env, const BIYOS_result *result, Figures &figures)
{
    for (BIYOS_index idx = 0; idx < BIYOS_getnrestest(result); ++idx)
    {
        double value = NAN;
        check(env,
              BIYOS_getrestest(result,
                               idx,
                               nullptr,
                               nullptr,
                               &value,
                               nullptr,
                               nullptr,
                               nullptr,
                               nullptr));
        if (!std::isnan(value))
        {
            figures.emplace_back(test_name(env, result, idx), value);
        }
    }
}

bool searched(const BIYOS_result *result)
{
    return BIYOS_getnresnode(result) > 0;
}

double tolerance(BIYOS_env *env, BIYOS_int option)
{
    double value = 0;
    check(env, BIYOS_getenvdblopt(env, option, &value));
    return value;
}

double allowance(BIYOS_env *env, const BIYOS_result *result, double optimum)
{
    const double scale = (std::max)(1.0, std::abs(optimum));
    if (searched(result))
    {
        return (std::max)(tolerance(env, BIYOS_OPT_OPTGAPABS),
                          scale * tolerance(env, BIYOS_OPT_OPTGAPREL));
    }
    return (std::min)(tolerance(env, BIYOS_OPT_GAPTOLABS),
                      scale * tolerance(env, BIYOS_OPT_GAPTOLREL));
}

void add_bound(BIYOS_env *env, const BIYOS_result *result, Figures &figures)
{
    double bound = NAN;
    check(env, BIYOS_getresbnd(result, &bound));
    figures.emplace_back("bound", bound);
}

std::string missed(double objective, double optimum)
{
    std::ostringstream text;
    text.precision(std::numeric_limits<double>::max_digits10);
    text << "objective " << objective << " against optimum " << optimum;
    return text.str();
}

int solve(const bench::Arguments &arguments)
{
    const EnvPtr env = bench::new_env();
    bench::Stopwatch watch;
    const ModelPtr model = bench::read_model(env.get(), arguments.source.c_str(), arguments.format);
    watch.lap("read");
    BIYOS_result *solved = nullptr;
    check(env.get(), BIYOS_solve(model.get(), &solved));
    const ResultPtr result(solved);
    watch.lap("solve");
    double objective = NAN;
    check(env.get(), BIYOS_getresobj(result.get(), &objective));
    const Outcome outcome = outcome_of(BIYOS_getrestrm(result.get()));
    Figures figures{{"claim", claim_of(BIYOS_getresclm(result.get()))}, {"objective", objective}};
    add_tests(env.get(), result.get(), figures);
    if (searched(result.get()))
    {
        add_bound(env.get(), result.get(), figures);
    }
    if (!arguments.optimum)
    {
        return finish(outcome, watch.times(), {}, figures);
    }
    const double optimum = *arguments.optimum;
    const double distance = std::abs(objective - optimum);
    figures.emplace_back("distance", distance);
    if (outcome.code != kConverged || distance <= allowance(env.get(), result.get(), optimum))
    {
        return finish(outcome, watch.times(), {}, figures);
    }
    return finish(kMismatch, watch.times(), missed(objective, optimum), figures);
}

}

int main(int argc, char **argv)
{
    const std::span<char *const> given(argv, static_cast<std::size_t>(argc));
    const std::optional<bench::Arguments> arguments = bench::arguments_of(given.subspan(1));
    if (!arguments)
    {
        std::cerr
            << "usage: solve [--scratch <folder>] <file> [fixed|nl|cbf] [--optimum <value>]\n";
        return bench::kError.code;
    }
    try
    {
        return solve(*arguments);
    }
    catch (const std::exception &error)
    {
        return finish(bench::kError, {}, error.what());
    }
}
