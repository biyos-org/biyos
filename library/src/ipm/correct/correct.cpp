#include "ipm/correct/correct.hpp"

#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

namespace biyos::ipm
{

void Correction::prepare(const linalg::LinearSolver::Capabilities &capabilities, bool definite)
{
    do_prepare(capabilities, definite);
    blind_ = !capabilities.inertia;
}

bool Correction::accepts(const linalg::Report &report,
                         const linalg::Inertia &expected) const noexcept
{
    if (blind_)
    {
        return report.claim != linalg::Report::Claim::None && !singular(report);
    }
    return report.inertia == expected;
}

bool Correction::projects() const noexcept
{
    return false;
}

bool Correction::singular(const linalg::Report &report) noexcept
{
    return !report.zeros.empty();
}

}
