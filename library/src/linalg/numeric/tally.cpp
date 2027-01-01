#include "linalg/numeric/tally.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/pivot/pivot.hpp"

#include <algorithm>
#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

namespace
{

Report::Claim worse(Report::Claim a, Report::Claim b) noexcept
{
    return a > b ? a : b;
}

void add_counts(Counts &sum, const Counts &more) noexcept
{
    sum.positive += more.positive;
    sum.negative += more.negative;
    sum.zero += more.zero;
    sum.pairs += more.pairs;
    sum.perturbed += more.perturbed;
    sum.nonfinite += more.nonfinite;
    sum.weak += more.weak;
}

Index late_of(const Elimination &elimination, Index planned) noexcept
{
    Index late = 0;
    for (const Index k : elimination.permutation.first(to_size(elimination.count)))
    {
        if (k >= planned)
        {
            ++late;
        }
    }
    return late;
}

}

void Tally::add(const Elimination &elimination, Index planned) noexcept
{
    add_counts(counts, elimination.counts);
    delayed += late_of(elimination, planned);
    claim = worse(claim, elimination.claim);
}

void Tally::refuse() noexcept
{
    claim = Report::Claim::None;
}

void Tally::merge(const Tally &other) noexcept
{
    add_counts(counts, other.counts);
    delayed += other.delayed;
    claim = worse(claim, other.claim);
}

void add_zeros(std::vector<Index> &zeros, const Store &store)
{
    const Diagonal d = store.diagonal();
    const std::span<const Index> order = store.order();
    std::size_t k = 0;
    for (const Index size : d.sizes)
    {
        if (size == 1 && is_zero(d.main[k]))
        {
            zeros.push_back(order[k]);
        }
        k += to_size(size);
    }
    std::ranges::sort(zeros);
}

void fill(Report &report, const Tally &tally, const Store &store)
{
    report.claim = tally.claim;
    if (tally.claim == Report::Claim::None)
    {
        return;
    }
    if (tally.counts.weak > 0)
    {
        report.claim = Report::Claim::Perturbed;
    }
    report.inertia = {.positive = tally.counts.positive,
                      .negative = tally.counts.negative,
                      .zero = tally.counts.zero};
    report.perturbed = tally.counts.perturbed;
    report.delayed = tally.delayed;
    report.rank = report.inertia.rank();
    add_zeros(report.zeros, store);
}

}
