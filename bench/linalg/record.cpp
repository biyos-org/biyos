#include "linalg/record.hpp"

#include "linalg/factor.hpp"
#include "linalg/systems.hpp"
#include "tool.hpp"

#include <biyos/biyos.h>

#include <sstream>
#include <string>

namespace bench
{

namespace
{

constexpr double kAccurate = 1e-8;
constexpr Outcome kSolved{.name = "solved", .code = 0};
constexpr Outcome kInaccurate{.name = "inaccurate", .code = 1};
constexpr Outcome kMismatch{.name = "mismatch", .code = 3};
constexpr Outcome kSingular{.name = "singular", .code = 4};

struct Verdict
{
    Outcome outcome;
    std::string detail;
};

std::string claim_name(BIYOS_int claim)
{
    if (claim == BIYOS_LDLCLM_EXACT)
    {
        return "exact";
    }
    if (claim == BIYOS_LDLCLM_NEAR)
    {
        return "perturbed";
    }
    return "none";
}

Inertia inertia_of(const BIYOS_ldlrep &report)
{
    return {.positive = report.npos, .negative = report.nneg, .zero = report.nzero};
}

Figures figures_of(const Matrix &matrix, const Factored &factored)
{
    const BIYOS_ldlrep &report = factored.report;
    Figures figures{
        {"size", static_cast<double>(matrix.size)},
        {"nonzeros", static_cast<double>(matrix.rows.size())},
        {"positive", static_cast<double>(report.npos)},
        {"negative", static_cast<double>(report.nneg)},
        {"zero", static_cast<double>(report.nzero)},
        {"delayed", static_cast<double>(report.ndelay)},
        {"perturbed", static_cast<double>(report.npert)},
        {"claim", claim_name(report.clm)},
    };
    if (factored.backward)
    {
        figures.emplace_back("backward", *factored.backward);
    }
    return figures;
}

Verdict verdict_of(const System &system, const Factored &factored)
{
    const Inertia found = inertia_of(factored.report);
    std::ostringstream detail;
    if (system.inertia && *system.inertia != found)
    {
        const Inertia &expected = *system.inertia;
        detail << "inertia " << found.positive << ' ' << found.negative << ' ' << found.zero
               << " against " << expected.positive << ' ' << expected.negative << ' '
               << expected.zero;
        return {.outcome = kMismatch, .detail = detail.str()};
    }
    if (!factored.backward)
    {
        detail << "singular with " << found.zero << " zero pivots";
        return {.outcome = kSingular, .detail = detail.str()};
    }
    if (!(*factored.backward <= kAccurate))
    {
        detail << "backward " << *factored.backward << " above " << kAccurate;
        return {.outcome = kInaccurate, .detail = detail.str()};
    }
    return {.outcome = kSolved, .detail = {}};
}

}

int report(const System &system, const Factored &factored)
{
    const Verdict verdict = verdict_of(system, factored);
    return finish(verdict.outcome,
                  factored.times,
                  verdict.detail,
                  figures_of(system.matrix, factored));
}

}
