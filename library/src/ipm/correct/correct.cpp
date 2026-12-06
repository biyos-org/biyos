#include "ipm/correct/correct.hpp"

#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

namespace biyos::ipm
{

void Correction::prepare(const linalg::LinearSolver::Capabilities &capabilities)
{
    do_prepare(capabilities);
    blind_ = !capabilities.inertia;
}

bool Correction::accepts(const linalg::Report &report,
                         const linalg::Inertia &expected) const noexcept
{
    if (blind_)
    {
        return report.claim != linalg::Report::Claim::None && report.zeros.empty();
    }
    return report.inertia == expected;
}

}
