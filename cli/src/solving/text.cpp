#include "solving/text.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <string_view>

namespace biyos::cli
{

namespace
{

struct Code
{
    BIYOS_int value;
    std::string_view name;
};

constexpr std::array kTerminations = {
    Code{.value = BIYOS_TRM_NONE, .name = "none"},
    Code{.value = BIYOS_TRM_OPTIMAL, .name = "optimal"},
    Code{.value = BIYOS_TRM_LOCAL, .name = "local"},
    Code{.value = BIYOS_TRM_NEARLOCAL, .name = "nearlocal"},
    Code{.value = BIYOS_TRM_ITERLIM, .name = "iterlim"},
    Code{.value = BIYOS_TRM_TIMELIM, .name = "timelim"},
    Code{.value = BIYOS_TRM_CPULIM, .name = "cpulim"},
    Code{.value = BIYOS_TRM_EVALLIM, .name = "evallim"},
    Code{.value = BIYOS_TRM_STOP, .name = "stop"},
    Code{.value = BIYOS_TRM_NODELIM, .name = "nodelim"},
    Code{.value = BIYOS_TRM_INFEAS, .name = "infeas"},
    Code{.value = BIYOS_TRM_LOCINFEAS, .name = "locinfeas"},
    Code{.value = BIYOS_TRM_UNBND, .name = "unbnd"},
    Code{.value = BIYOS_TRM_SLOW, .name = "slow"},
    Code{.value = BIYOS_TRM_NUMERIC, .name = "numeric"},
};

constexpr std::array kStatuses = {
    Code{.value = BIYOS_RES_NONE, .name = "none"},
    Code{.value = BIYOS_RES_FEAS, .name = "feas"},
    Code{.value = BIYOS_RES_NEARFEAS, .name = "nearfeas"},
    Code{.value = BIYOS_RES_INFEAS, .name = "infeas"},
    Code{.value = BIYOS_RES_CER, .name = "cer"},
    Code{.value = BIYOS_RES_NEARCER, .name = "nearcer"},
    Code{.value = BIYOS_RES_UNKNOWN, .name = "unknown"},
};

constexpr std::array kClaims = {
    Code{.value = BIYOS_CLM_NONE, .name = "none"},
    Code{.value = BIYOS_CLM_LOCAL, .name = "local"},
    Code{.value = BIYOS_CLM_GLOBAL, .name = "global"},
};

constexpr std::array kFits = {
    Code{.value = BIYOS_FIT_NONE, .name = "none"},
    Code{.value = BIYOS_FIT_EXACT, .name = "exact"},
    Code{.value = BIYOS_FIT_TOL, .name = "tol"},
};

constexpr std::array kVerdicts = {
    Code{.value = BIYOS_VRD_PASS, .name = "pass"},
    Code{.value = BIYOS_VRD_FAIL, .name = "fail"},
    Code{.value = BIYOS_VRD_SKIP, .name = "skip"},
};

std::string name_in(std::span<const Code> codes, BIYOS_int value)
{
    for (const Code &code : codes)
    {
        if (code.value == value)
        {
            return std::string(code.name);
        }
    }
    return std::to_string(value);
}

}

std::string termination_name(BIYOS_int code)
{
    return name_in(kTerminations, code);
}

std::string status_name(BIYOS_int code)
{
    return name_in(kStatuses, code);
}

std::string claim_name(BIYOS_int code)
{
    return name_in(kClaims, code);
}

std::string fit_name(BIYOS_int code)
{
    return name_in(kFits, code);
}

std::string verdict_name(BIYOS_int code)
{
    return name_in(kVerdicts, code);
}

std::string number_text(BIYOS_real value)
{
    if (std::isnan(value))
    {
        return "-";
    }
    std::array<char, 32> digits{};
    std::snprintf(digits.data(), digits.size(), "%.17g", value);
    return digits.data();
}

}
