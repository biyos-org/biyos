#include "core/stopping/global.hpp"

#include "core/env/status.hpp"
#include "core/stopping/stopping.hpp"

#include <algorithm>
#include <array>

namespace biyos::stopping
{

namespace
{

constexpr std::array kGlobalSlots{
    Slot{.name = kOptimalityGap, .brick = kOptimalityGap},
    Slot{.name = kNodes, .brick = kNodes},
    Slot{.name = kDeadline, .brick = kDeadline},
};

TerminationStatus status_of(Claim claim) noexcept
{
    switch (claim)
    {
    case Claim::Global:
        return TerminationStatus::Optimal;
    case Claim::Local:
        return TerminationStatus::LocallySolved;
    case Claim::None:
        return TerminationStatus::NotSolved;
    }
    return TerminationStatus::NotSolved;
}

void settle(Report &report, TerminationStatus status, Claim claim) noexcept
{
    report.status = status;
    report.claim = claim;
}

bool proved(const Check &check) noexcept
{
    return check.status == TerminationStatus::Optimal;
}

bool infeasible(const Tree &tree) noexcept
{
    return tree.open == 0 && tree.refuted && !tree.incumbent;
}

void conclude_search(Report &report, const Record &record) noexcept
{
    if (!record.tree)
    {
        settle(report, TerminationStatus::NotSolved, Claim::None);
        return;
    }
    const Tree &tree = *record.tree;
    const Claim found = tree.incumbent ? tree.incumbent->claim : Claim::None;
    if (converged(report))
    {
        const Claim claim = std::ranges::any_of(report.checks, proved) ? Claim::Global : found;
        settle(report, status_of(claim), claim);
        return;
    }
    if (infeasible(tree))
    {
        settle(report, TerminationStatus::Infeasible, Claim::Global);
        return;
    }
    if (const Check *limit = limit_of(report))
    {
        settle(report, limit->status, found);
        return;
    }
    if (tree.open == 0 && tree.incumbent)
    {
        settle(report, status_of(found), found);
        return;
    }
    if (tree.open > 0 || tree.undecided)
    {
        settle(report, TerminationStatus::NotSolved, Claim::None);
        return;
    }
    settle(report, TerminationStatus::LocallyInfeasible, Claim::Local);
}

}

Preset global_preset() noexcept
{
    return {.slots = kGlobalSlots, .conclusion = conclude_search};
}

void restrain(Report &report, Claim most) noexcept
{
    const Claim claimed = report.claim;
    if (claimed <= most)
    {
        return;
    }
    report.claim = most;
    if (report.status == status_of(claimed))
    {
        report.status = status_of(most);
    }
}

}
