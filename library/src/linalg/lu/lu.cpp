#include "linalg/lu/lu.hpp"

#include "core/options/options.hpp"
#include "core/text/text.hpp"
#include "linalg/lu/elimination/phases.hpp"
#include "linalg/sparse/partner.hpp"

#include <utility>

namespace biyos::linalg
{

Lu::Lu(const Tolerances &tolerances) : tolerances_(tolerances) {}

const Deficiency &Lu::factor(const Source &source,
                             std::span<const Index> chosen,
                             Real u,
                             Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "lu");
    size_ = lu::kNone;
    check_source(source, chosen, u, marks_);
    const Index size = source.columns.height();
    const lu::Rule rule{.u = u, .small = tolerances_.threshold<Option::PivotThresholdSmall>()};
    lu::Capacities capacities = capacities_;
    Index growths = 0;
    while (lu::eliminate(elimination_, source, chosen, rule, capacities) == lu::Room::Short)
    {
        lu::grow(capacities, size);
        ++growths;
    }
    lu::deficiency_of(elimination_, deficiency_);
    scratch_.values.assign(to_size(size), 0.0);
    scratch_.magnitudes.assign(to_size(size), 0.0);
    scratch_.terms.assign(to_size(size), 0);
    capacities_ = capacities;
    growths_ = growths;
    logical_ = value_of(source.logical);
    size_ = size;
    return deficiency_;
}

Deficiency Lu::complete()
{
    check_factor();
    lu::complete(elimination_, deficiency_, logical_);
    Deficiency pairs;
    std::swap(pairs, deficiency_);
    return pairs;
}

void Lu::solve(std::span<Real> x)
{
    check_size(x);
    lu::solve(elimination_.factors, scratch_, x);
}

void Lu::solve_transposed(std::span<Real> x)
{
    check_size(x);
    lu::solve_transposed(elimination_.factors, scratch_, x);
}

const lu::Factors &Lu::factors() const
{
    check_factor();
    return elimination_.factors;
}

Index Lu::growths() const noexcept
{
    return growths_;
}

Offset Lu::scans() const noexcept
{
    return elimination_.scans;
}

void Lu::check_factor() const
{
    if (size_ == lu::kNone)
    {
        refuse("factor", "none has succeeded");
    }
}

void Lu::check_size(std::span<const Real> x) const
{
    check_factor();
    if (to_index(x.size()) != size_)
    {
        refuse("right-hand side", text_of(x.size()) + " for size " + text_of(size_));
    }
}

}
