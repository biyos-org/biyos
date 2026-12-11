#include "capi/bricks/report.hpp"

#include "biyos/biyos.h"
#include "capi/utils/arrays.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/factor/factor.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>

namespace biyos::capi
{

namespace
{

using Claim = linalg::Report::Claim;

Claim claim_of(BIYOS_int claim)
{
    switch (claim)
    {
    case BIYOS_LDLCLM_NONE:
        return Claim::None;
    case BIYOS_LDLCLM_EXACT:
        return Claim::Exact;
    case BIYOS_LDLCLM_NEAR:
        return Claim::Perturbed;
    }
    throw Error(ErrorKind::Brick,
                std::string(linalg::LinearSolver::kRole),
                "reported claim " + text_of(claim));
}

BIYOS_int code_of(Claim claim) noexcept
{
    switch (claim)
    {
    case Claim::None:
        return BIYOS_LDLCLM_NONE;
    case Claim::Exact:
        return BIYOS_LDLCLM_EXACT;
    case Claim::Perturbed:
        return BIYOS_LDLCLM_NEAR;
    }
    return BIYOS_LDLCLM_NONE;
}

constexpr std::size_t kReported = offsetof(BIYOS_ldlrep, ndelay) + sizeof(BIYOS_index);

}

void read_report(const BIYOS_ldlrep &rep, Index size, linalg::Report &report)
{
    report.claim = claim_of(rep.clm);
    const Index count = std::clamp(rep.nzero, Index{0}, size);
    const std::span<const BIYOS_index> zeros = given(rep.zeroidx, to_size(count));
    report.zeros.assign(zeros.begin(), zeros.end());
    report.inertia = {.positive = rep.npos, .negative = rep.nneg, .zero = rep.nzero};
    report.rank = rep.rank;
    report.perturbed = rep.npert;
    report.delayed = rep.ndelay;
}

void check_size(const BIYOS_ldlrep &rep)
{
    if (rep.size < kReported)
    {
        const std::string reason =
            "has size " + text_of(rep.size) + ", below " + text_of(kReported);
        throw Error(ErrorKind::InvalidArgument, "argument 'rep'", reason);
    }
}

void write_report(const linalg::Report &report, BIYOS_ldlrep &rep)
{
    rep.clm = code_of(report.claim);
    rep.npos = report.inertia.positive;
    rep.nneg = report.inertia.negative;
    rep.nzero = report.inertia.zero;
    rep.rank = report.rank;
    rep.npert = report.perturbed;
    rep.ndelay = report.delayed;
    write_array(std::span<const Index>(report.zeros), rep.zeroidx);
}

}
