#include "linalg/lu/lu.hpp"

#include "core/numeric/finite.hpp"
#include "core/options/options.hpp"
#include "core/text/text.hpp"
#include "linalg/lu/elimination/phases.hpp"
#include "linalg/sparse/partner.hpp"

#include <utility>

namespace biyos::linalg
{

Lu::Lu(const Tolerances &tolerances, Real store) : tolerances_(tolerances), store_(store)
{
    if (!(store >= 0.0 && bounded(store)))
    {
        refuse("store", text_of(store) + " is not a finite multiple at least 0");
    }
}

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
    load(size);
    capacities_ = capacities;
    growths_ = growths;
    logical_ = value_of(source.logical);
    size_ = size;
    return deficiency_;
}

Deficiency Lu::complete()
{
    check_factor();
    if (deficiency_.rejected.empty())
    {
        return Deficiency{};
    }
    const Index size = size_;
    size_ = lu::kNone;
    lu::complete(elimination_, deficiency_, logical_);
    load(size);
    size_ = size;
    Deficiency pairs;
    std::swap(pairs, deficiency_);
    return pairs;
}

lu::Update Lu::replace(Index position, lu::Column column, Real pivot)
{
    check_complete();
    const lu::Change change{.position = position, .column = column, .pivot = pivot};
    lu::check_change(change, size_, spare_);
    const lu::Candidate candidate = lu::candidate_of(product(), updates_, scratch_, spare_, change);
    const lu::Update update = lu::judge(tolerances_, updates_, candidate, change);
    if (update == lu::Update::Done)
    {
        const Index size = size_;
        size_ = lu::kNone;
        lu::apply(updates_, candidate, position, scratch_.values, spare_);
        size_ = size;
    }
    return update;
}

void Lu::solve(std::span<Real> x)
{
    check_size(x);
    lu::solve(product(), scratch_, x);
    touch();
}

void Lu::solve_transposed(std::span<Real> x)
{
    check_size(x);
    lu::solve_transposed(product(), scratch_, x);
    touch();
}

const lu::Factors &Lu::factors() const
{
    check_factor();
    return elimination_.factors;
}

const lu::Updates &Lu::updates() const
{
    check_factor();
    return updates_;
}

lu::Counts Lu::counts() const
{
    check_factor();
    lu::Counts counts = lu::counts_of(product());
    counts.touched = touched_;
    counts.built = built_;
    return counts;
}

Index Lu::growths() const noexcept
{
    return growths_;
}

Offset Lu::scans() const noexcept
{
    return elimination_.scans;
}

lu::Product Lu::product() const noexcept
{
    return lu::Product{.factors = elimination_.factors,
                       .etas = updates_.etas,
                       .upper = updates_.upper};
}

void Lu::load(Index size)
{
    const lu::Factors &factors = elimination_.factors;
    lu::load(updates_, spare_, factors, size, lu::store_of(factors, store_));
    built_ = lu::visits_of(elimination_);
    touched_ = 0;
}

void Lu::touch() noexcept
{
    touched_ += lu::counts_of(product()).pass();
}

void Lu::check_complete() const
{
    check_factor();
    if (to_index(elimination_.factors.pivots.size()) != size_)
    {
        refuse("factor", "is deficient until it is completed");
    }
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
