#include "linalg/refine/refine.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/options/table.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"
#include "linalg/sparse/block.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <variant>

namespace biyos::linalg
{

namespace
{

[[noreturn]] void refuse(const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, "refining", reason);
}

template <typename Rule> void check_range(Option option, decltype(Rule::lower) value)
{
    const OptionSpec &row = row_of(option_table(), option);
    const Rule &rule = std::get<Rule>(row.rule);
    if (!(value >= rule.lower && value <= rule.upper))
    {
        refuse(std::string(row.name) + " is " + text_of(value) + ", outside " +
               interval_of(rule.lower, rule.upper));
    }
}

void check_settings(const Refining::Settings &settings)
{
    check_range<DoubleRule>(Option::RefineTarget, settings.target);
    check_range<DoubleRule>(Option::RefineRatio, settings.ratio);
    check_range<IntRule>(Option::RefineCap, settings.cap);
}

void check_shape(const std::string &name, const Block &block, Index rows, Index columns)
{
    if (block.rows() != rows || block.columns() > columns)
    {
        refuse(name + " is " + text_of(block.rows()) + " by " + text_of(block.columns()) +
               ", prepared for " + text_of(rows) + " by at most " + text_of(columns));
    }
}

void check_size(const std::string &name, std::span<const Real> values, Index size)
{
    if (values.size() != to_size(size))
    {
        refuse(name + " has " + text_of(values.size()) + " entries, prepared for " + text_of(size));
    }
}

void check_finite(const std::string &name, std::span<const Real> values)
{
    const std::size_t entry = first_nonfinite(values);
    if (entry < values.size())
    {
        refuse(name + " entry " + text_of(entry) + " is not finite");
    }
}

}

void Refining::prepare(Index size, Index columns, Index steps)
{
    if (columns < 0)
    {
        refuse("columns " + text_of(columns) + " is negative");
    }
    if (steps < 0)
    {
        refuse("steps " + text_of(steps) + " is negative");
    }
    residual_ = Residual(size);
    results_.assign(to_size(columns), {});
    forget();
    reserve(size, steps);
}

void Refining::forget() noexcept
{
    weighed_ = false;
}

bool Refining::refines() const noexcept
{
    return true;
}

void Refining::weigh(const Operator &a)
{
    if (!weighed_)
    {
        residual_.weigh(a);
        weighed_ = true;
    }
}

std::span<const Refinement> Refining::run(const Operator &a,
                                          const Inverse &inverse,
                                          const Block &b,
                                          Block &x,
                                          const Settings &settings,
                                          Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "refine");
    check_settings(settings);
    const Index columns = static_cast<Index>(results_.size());
    check_shape("b", b, residual_.size(), columns);
    check_shape("x", x, residual_.size(), columns);
    if (x.columns() != b.columns())
    {
        refuse("columns of x and b are " + text_of(x.columns()) + " and " + text_of(b.columns()));
    }
    check_finite("b", b.values());
    check_finite("x", x.values());
    weigh(a);
    for (Index j = 0; j < b.columns(); ++j)
    {
        results_[to_size(j)] =
            do_refine(a, inverse, b.column(j), x.column(j), settings, residual_, timing);
    }
    return std::span<const Refinement>(results_).first(to_size(b.columns()));
}

Refinement Refining::run(const Operator &a,
                         const Inverse &inverse,
                         std::span<const Real> b,
                         const Judge::Leeway &leeway,
                         std::span<Real> x,
                         const Settings &settings,
                         Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "refine");
    check_settings(settings);
    check_size("b", b, residual_.size());
    check_size("floor", leeway.floor, residual_.size());
    check_size("share", leeway.share, residual_.size());
    check_size("x", x, residual_.size());
    check_finite("b", b);
    check_finite("x", x);
    weigh(a);
    return do_settle(a, inverse, b, leeway, x, settings, residual_, timing);
}

Refinement Refining::do_settle(const Operator &a,
                               const Inverse &inverse,
                               std::span<const Real> b,
                               const Judge::Leeway &,
                               std::span<Real> x,
                               const Settings &settings,
                               Residual &residual,
                               Timing timing)
{
    using Outcome = Refinement::Outcome;
    Refinement result = do_refine(a, inverse, b, x, settings, residual, timing);
    if (result.outcome != Outcome::Converged)
    {
        result.outcome = Outcome::Refused;
    }
    return result;
}

Refining::Settings settings_of(const Lookup &lookup)
{
    return {
        .target = Tolerances(lookup).threshold<Option::RefineTarget>(),
        .ratio = lookup.get_double(Option::RefineRatio),
        .cap = lookup.get_int(Option::RefineCap),
    };
}

}
