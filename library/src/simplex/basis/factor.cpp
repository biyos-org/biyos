#include "simplex/basis/factor.hpp"

#include "core/env/error.hpp"
#include "core/numeric/finite.hpp"
#include "core/text/text.hpp"
#include "linalg/lu/source.hpp"
#include "linalg/lu/update.hpp"
#include "linalg/sparse/columns.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace biyos::simplex
{

namespace
{

using linalg::Columns;
using linalg::Deficiency;
using linalg::Source;
using linalg::lu::Counts;
using linalg::lu::Update;

constexpr Real kStore = 2.0;

struct Padded
{
    Columns pattern;
    std::vector<Index> chosen;
};

[[noreturn]] void refuse(const std::string &reason)
{
    throw Error(ErrorKind::Internal, "basis factor", reason);
}

void check_statuses(const Basis &basis, const Columns &pattern)
{
    const std::size_t statuses = basis.statuses().size();
    const std::size_t variables = to_size(pattern.width()) + to_size(pattern.height());
    if (statuses != variables)
    {
        refuse(text_of(statuses) + " statuses for " + text_of(variables) + " variables");
    }
}

void check_finite(std::span<const Real> x)
{
    const std::size_t entry = first_nonfinite(x);
    if (entry < x.size())
    {
        refuse("entry " + text_of(entry) + " of the right-hand side is not finite");
    }
}

Source source_of(const Columns &pattern, std::span<const Real> values) noexcept
{
    return Source{.columns = pattern, .values = values, .logical = linalg::Logical::Negated};
}

Padded padded(const Columns &pattern, std::span<const Index> header)
{
    const Index empty = pattern.width();
    std::vector<Offset> starts(pattern.starts().begin(), pattern.starts().end());
    starts.push_back(pattern.entries());
    std::vector<Index> rows(pattern.rows().begin(), pattern.rows().end());
    std::vector<Index> chosen;
    chosen.reserve(header.size());
    for (const Index j : header)
    {
        const Index shifted = j < empty ? j : j + 1;
        chosen.push_back(j == kVacant ? empty : shifted);
    }
    return Padded{.pattern = Columns(pattern.height(), std::move(starts), std::move(rows)),
                  .chosen = std::move(chosen)};
}

}

Factor::Factor(const Matrix &columns, const Tolerances &tolerances, Real u)
    : columns_(columns), lu_(tolerances, kStore), u_(u)
{
}

Deficiency Factor::refactor(const Basis &basis, Timing timing)
{
    check_statuses(basis, columns_.pattern);
    ready_ = false;
    load(basis.header(), timing);
    Deficiency deficiency = lu_.complete();
    updated_ = 0;
    passes_ = 0;
    ++tally_.refactors;
    tally_.nonzeros += lu_.counts().pass();
    ready_ = true;
    return deficiency;
}

Next Factor::replace(const Exchange &exchange, Real pivot)
{
    check_ready();
    const Offset pass = lu_.counts().pass();
    const Update update = apply(exchange, pivot);
    updated_ += pass;
    ++passes_;
    switch (update)
    {
    case Update::Unstable:
        return unstable();
    case Update::Stale:
        ready_ = false;
        return Next::Refactor;
    case Update::Done:
        ready_ = !due();
        return ready_ ? Next::Continue : Next::Refactor;
    }
    return Next::Refactor;
}

Next Factor::solve(std::span<Real> x)
{
    check_ready();
    check_finite(x);
    lu_.solve(x);
    return answered(x);
}

Next Factor::solve_transposed(std::span<Real> x)
{
    check_ready();
    check_finite(x);
    lu_.solve_transposed(x);
    return answered(x);
}

const linalg::Lu &Factor::lu() const noexcept
{
    return lu_;
}

Tally Factor::tally() const noexcept
{
    return tally_;
}

void Factor::load(std::span<const Index> header, Timing timing)
{
    if (std::ranges::find(header, kVacant) == header.end())
    {
        const Source source = source_of(columns_.pattern, columns_.values);
        lu_.factor(source, header, u_, timing);
        return;
    }
    const Padded padding = padded(columns_.pattern, header);
    const Source source = source_of(padding.pattern, columns_.values);
    lu_.factor(source, padding.chosen, u_, timing);
}

Update Factor::apply(const Exchange &exchange, Real pivot)
{
    const Index entering = exchange.entering;
    const Index width = columns_.pattern.width();
    if (entering < 0 || entering - width >= columns_.pattern.height())
    {
        refuse("variable " + text_of(entering) + " is out of range");
    }
    if (entering < width)
    {
        const Source source = source_of(columns_.pattern, columns_.values);
        const linalg::lu::Column column{.rows = columns_.pattern.column(entering),
                                        .values = column_values(source, entering)};
        return lu_.replace(exchange.position, column, pivot);
    }
    const std::array<Index, 1> rows{entering - width};
    const std::array<Real, 1> values{value_of(linalg::Logical::Negated)};
    return lu_.replace(exchange.position, {.rows = rows, .values = values}, pivot);
}

Next Factor::answered(std::span<const Real> x)
{
    ++passes_;
    return all_finite(x) ? Next::Continue : unstable();
}

Next Factor::unstable()
{
    const bool fresh = lu_.updates().etas.steps.empty();
    if (fresh && !(u_ < 1.0))
    {
        return Next::Reject;
    }
    u_ = 1.0;
    ready_ = false;
    return Next::Repeat;
}

bool Factor::due() const
{
    const Counts counts = lu_.counts();
    return passes_ * counts.pass() > counts.built + updated_ + counts.touched;
}

void Factor::check_ready() const
{
    if (!ready_)
    {
        refuse("a refactor is due");
    }
}

}
