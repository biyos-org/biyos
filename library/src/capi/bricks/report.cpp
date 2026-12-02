#include "capi/bricks/report.hpp"

#include "biyos/biyos.h"
#include "capi/utils/arrays.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/factor/factor.hpp"

#include <algorithm>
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
    case BIYOS_FACTORCLM_NONE:
        return Claim::None;
    case BIYOS_FACTORCLM_EXACT:
        return Claim::Exact;
    case BIYOS_FACTORCLM_PERTURBED:
        return Claim::Perturbed;
    }
    throw Error(ErrorKind::Brick,
                std::string(linalg::LinearSolver::kRole),
                "reported claim " + text_of(claim));
}

}

void read_report(const BIYOS_factorrep &rep, Index size, linalg::Report &report)
{
    report.claim = claim_of(rep.clm);
    const Index count = std::clamp(rep.nzero, Index{0}, size);
    const std::span<const BIYOS_index> zeros = given(rep.zeroidx, to_size(count));
    report.zeros.assign(zeros.begin(), zeros.end());
    report.inertia = {.positive = rep.npos, .negative = rep.nneg, .zero = rep.nzero};
    report.rank = rep.rank;
    report.perturbed = rep.perturbed;
    report.delayed = rep.delayed;
}

}
